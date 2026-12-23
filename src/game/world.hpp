#pragma once
// Live game state: sides with their object pools, units, buildings, map cells, tick
// counter, RNG. Field meanings and update logic mirror the original game's model
// (re/notes/map-and-spawn.md, re/notes/movement.md); the C++ layout is our own.
// Pure logic: no SDL / OS calls, deterministic.
//
// Source layout:
//   world.cpp    - object pools, model tick (ModelUpdate), UpdateUnit state machine, orders
//   spawn.cpp    - mission setup (Setup_SpawnMapObjects, ModelAddUnit/Building/Concrete)
//   movement.cpp - MoveUnit, GetNextSquare, CanUnitUseSquare, GetSpeed, turning, occupancy
//   pathfind.cpp - FindPath / SmoothPath
//   combat.cpp   - targeting, FireAt, attack states, DamageTiles, DestroyUnit/Building
//   projectiles.cpp - bullets and explosions (ModelAddBullet/Explosion, UpdateBullet/Explosion)
//   buildings.cpp - UpdateBuilding (turrets, decay, animation counters, death)
//   economy.cpp  - cash/spice drip and storage, power, building repair, harvesting states 11-16,
//                  free-harvester deliveries, carryalls (FlyUnit, pickup queue), starport upkeep
//   production.cpp - build queues, costs/speeds, sidebar icons (prerequisites), placement, sell,
//                  primary building, upgrades, MCV deploy; the public economy/production API
//   shroud.cpp   - local player's shroud: RevealCircle, UpdateShroudInRegion, unit/building sight
//   mission.cpp  - .MIS events and conditions (Mission__CheckEvents), win/lose, timer, messages
//   ai.cpp       - the computer player (CAI: InitAI / ActivateAI / DoAI and helpers)

#include "formats/bintables.hpp"
#include "game/battle_events.hpp"
#include "formats/map.hpp"
#include "formats/mis.hpp"
#include "formats/techpos.hpp"
#include "formats/templates.hpp"
#include "formats/tileatr.hpp"
#include "formats/vars.hpp"
#include "game/ai.hpp"
#include "game/coop.hpp"
#include "game/coord_rules.hpp"
#include "game/pathfind.hpp"
#include "game/random.hpp"
#include "game/veterancy.hpp"

#include <array>
#include <memory>
#include <cstdint>
#include <string>
#include <vector>

namespace d2k::game {

constexpr int kMaxSides = 8;
constexpr int kObjectsPerSide = 1000;     // CSide::objects[1000], shared by all object kinds
constexpr int kMaxUnitsPerSide = kObjectsPerSide;  // UpdateUnit 0x497b90 assert
// "Unit limit: Unlimited" (not original, Rules::unlimitedObjects): a full pool grows by
// kPoolGrowStep slots up to this ceiling (Cell::buildingIndex and the AI's records keep indices
// in 16 bits). The capacity is reserved at game start, so growing never moves an object.
constexpr int kMaxObjectsUnlimited = 10000;
constexpr int kPoolGrowStep = 1000;
// The Generate*Order functions (0x459450..0x459c40) put at most 0x40 unit indices into one
// order; "Order limit: Unlimited" (not original) lifts it (World::setOrderUnitLimit).
constexpr int kOrderUnitsOriginal = 64;
// MissionMessage::textId of ModelAddUnit / ModelAddBuilding's "ReachedUnitLimit" message (a
// text key, not an index: the frontend looks the key up in Text.UIB).
constexpr int kTextReachedUnitLimit = -2;
constexpr int kRouteLength = 12;
constexpr int kNoIndex = 0xFFFF;          // "no object" in 16-bit index fields

// Fixed-point helpers: positions are 16.16 pixels; tiles are 32 px.
constexpr std::int32_t kFix = 1 << 16;
constexpr std::int32_t toFix(int pixels) { return pixels * kFix; }
constexpr int fixToPixel(std::int32_t f) { return f >> 16; }
constexpr int fixToTile(std::int32_t f) { return (f >> 16) >> 5; }
constexpr std::int32_t tileCentre(int tile) { return toFix(tile * 32 + 16); }

// Cell flag bits (cell +4; re/notes/map-and-spawn.md §1.3).
namespace cell_flags {
constexpr std::uint32_t kOwnerMask = 0x7;          // side of whatever occupies the cell
constexpr std::uint32_t kVehicle = 0x8;            // ground vehicle
constexpr std::uint32_t kBuilding = 0x10;          // solid building tile
constexpr std::uint32_t kInfantryMask = 0x3E0;     // 0x20 << spot, spot 0..4
constexpr std::uint32_t kAnyUnit = 0x3E8;
constexpr std::uint32_t kOccupied = 0x3F8;
constexpr std::uint32_t kWall = 0x400;
constexpr std::uint32_t kConcrete = 0x800;
constexpr std::uint32_t kCrate = 0x1000;
constexpr std::uint32_t kDriveOn = 0x2000;
constexpr std::uint32_t kWalkOn = 0x4000;
constexpr std::uint32_t kBuildOn = 0x8000;
constexpr std::uint32_t kSand = 0x10000;
constexpr std::uint32_t kConcreteOwnerMask = 0xE0000;  // bits 17-19
constexpr std::uint32_t kSpiceMask = 0x700000;         // bits 20-22, amount 0..7
constexpr std::uint32_t kFlyer = 0x800000;
constexpr std::uint32_t kWorm = 0x1000000;
constexpr std::uint32_t kInfantryOwnerMask = 0xE000000;  // bits 25-27
constexpr std::uint32_t kExitTile = 0x10000000;
constexpr int kConcreteOwnerShift = 17, kSpiceShift = 20, kInfantryOwnerShift = 25, kTerrainShift = 29;
}  // namespace cell_flags

// Unit flag bits (Unit +0x08; re/notes/movement.md §0).
namespace unit_flags {
constexpr std::uint32_t kAttacked = 0x1;
constexpr std::uint32_t kFired = 0x2;
constexpr std::uint32_t kCloaked = 0x4;
constexpr std::uint32_t kStealth = 0x10;
constexpr std::uint32_t kTurningInPlace = 0x20;
constexpr std::uint32_t kFlying = 0x40;
constexpr std::uint32_t kCarried = 0x100;
constexpr std::uint32_t kFixedBarrel = 0x8000;
constexpr std::uint32_t kDeathHand = 0x20000;
constexpr std::uint32_t kNotDrawn = 0x200000;
constexpr std::uint32_t kGone = 0x400000;          // UNCERTAIN name: set when crushed/carried away
constexpr std::uint32_t kSelfHealing = 0x800000;
constexpr std::uint32_t kDrawnBehind = 0x1000000;  // infantry on a vehicle's cell
constexpr std::uint32_t kDeviated = 0x1000;        // ChangeUnitOwner'd by a deviator (returns to oldSide)
constexpr std::uint32_t kChangedOwner = 0x2000000; // set on the copy made by ChangeUnitOwner
constexpr std::uint32_t kInvulnerable = 0x8000000;
constexpr std::uint32_t kBlockToMarked = 0x10000000;
constexpr std::uint32_t kRecheckRoute = 0x40000000;
constexpr std::uint32_t kStateChanged = 0x80000000;
constexpr std::uint32_t kExcluded = 0x400140;      // dead/carried/flying: not in tile queries
}  // namespace unit_flags

// Building flag bits (Building +0x28; dune2000-sp-patches side.h BuildingFlags).
namespace building_flags {
constexpr std::uint32_t kRepairing = 0x1;
constexpr std::uint32_t kBuildup = 0x2;        // build-up animation running (+0x3e counter)
constexpr std::uint32_t kSelling = 0x4;        // sell animation running (+0x3e counts down)
constexpr std::uint32_t kSold = 0x8;
constexpr std::uint32_t kAnimPermanent = 0x10;
constexpr std::uint32_t kAnimOnce = 0x20;
constexpr std::uint32_t kHasAnimation = 0x40;
constexpr std::uint32_t kPrimary = 0x80;
constexpr std::uint32_t kSelectable = 0x200;   // template flag: selectable/repairable, smokes, survivors
constexpr std::uint32_t kWasAttacked = 0x1000;
constexpr std::uint32_t kNoSurvivors = 0x2000; // DestroyBuilding(.., 1)
constexpr std::uint32_t kDecays = 0x8000;
constexpr std::uint32_t kDontRemoveTiles = 0x10000;
constexpr std::uint32_t kWasSold = 0x20000;
constexpr std::uint32_t kReleaseInfantry = 0x40000;
constexpr std::uint32_t kInfantryReleased = 0x80000;
constexpr std::uint32_t kHasSkirt = 0x200000;
constexpr std::uint32_t kNoConcrete = 0x400000;
constexpr std::uint32_t kCapturable = 0x400;   // template flag: an engineer may take it
// Not original ("Construction: On site", on_site.cpp): the building is not finished. It stands and can be shot at, but it
// counts for nothing. Building::buildupTick then holds the progress (siteProgress) and the last step (siteStep).
constexpr std::uint32_t kSite = 0x40000000;
constexpr std::uint32_t kRising = kBuildup | kSelling | kSite;  // not standing yet / no more: nothing of it works
}  // namespace building_flags

// Weapon (bullet) flag bits (WeaponTemplate::flags, copied to Bullet +0x04).
namespace weapon_flags {
constexpr std::uint32_t kArc = 0x1;            // ballistic arc (FallSpeed)
constexpr std::uint32_t kShadow = 0x2;         // drawn with a ground shadow (set by kArc / kFalling)
constexpr std::uint32_t kTrail = 0x10;         // trail explosion every tick
constexpr std::uint32_t kHoming = 0x20;
constexpr std::uint32_t kDeviator = 0x40;      // DamageTiles "deviate" argument
constexpr std::uint32_t kAnimated = 0x80;      // frame cycles instead of following the direction
constexpr std::uint32_t kFalling = 0x100;      // starts at the firer's height and falls (debris)
constexpr std::uint32_t kAdditive = 0x200;     // render only
constexpr std::uint32_t kBounce = 0x400;
constexpr std::uint32_t kRangeLimited = 0x800; // flies `range` px; damages along the 2nd half
constexpr std::uint32_t kStopsAtWalls = 0x1000;
}  // namespace weapon_flags

// Explosion flag bits (Explosion +0x04 = animationArtFlags[type] ^ ModelAddExplosion flags).
namespace explosion_flags {
constexpr std::uint32_t kRises = 0x1;          // PosZ += 2 px per tick
constexpr std::uint32_t kHouseRemap = 0x8;
constexpr std::uint32_t kHidden = 0x20;        // not drawn until the first frame advance
constexpr std::uint32_t kBlink = 0x400;        // muzzle flash: 8 ticks, pattern bits
constexpr std::uint32_t kBlinkOff = 0x800;     // hidden this tick (kBlink)
constexpr std::uint32_t kDrift = 0x1000;       // add (DriftX, DriftY) once
}  // namespace explosion_flags

// Unit template SpecialBehavior values used by the model.
namespace behaviour {
constexpr int kNone = 0, kHarvester = 1, kCarryall = 2, kEngineer = 3, kSaboteur = 4, kSandworm = 5,
              kMcv = 6, kDevastator = 7, kFrigate = 8, kOrnithopter = 9, kDeathHand = 10, kSardaukar = 11, kFremen = 12,
              kThumper = 14, kBird = 15;
// Not original (docs/play-as.md "Sardaukar drop"): the skirmish / multiplayer Emperor's palace power. No such value in
// Templates.bin: World adds a template with it to its own copy of the templates (World::sardaukarDropType()).
constexpr int kSardaukarDrop = 0xd0;
}
// Palace powers / special weapons: built automatically, launched by an order (World::orderSpecialWeapon). The ones that
// need a target cell: the ornithopter air strike, the Death Hand and the Sardaukar drop.
inline bool isPalacePower(int beh) {
    return beh == behaviour::kOrnithopter || beh == behaviour::kDeathHand || beh == behaviour::kSaboteur || beh == behaviour::kFremen ||
           beh == behaviour::kSardaukarDrop;
}
inline bool palacePowerTargets(int beh) {
    return beh == behaviour::kOrnithopter || beh == behaviour::kDeathHand || beh == behaviour::kSardaukarDrop;
}
// The Sardaukar drop (not original; owner 2026-12-10): squad size (fixed by the owner) and the charge speed (the
// template's buildSpeed: progress per tick at full power, done at 0x5a00; the Fremen's is 5 = 4608 ticks; 4 = 5760 ticks, tuned
// with the Guild favour and the Imperial tribute below in the balance sweep, docs/play-as.md).
inline constexpr int kSardaukarDropSquad = 5;
inline constexpr std::uint32_t kSardaukarDropBuildSpeed = 4;
// The skirmish / multiplayer Emperor's other perks (not original; owner 2026-12-10, docs/play-as.md): "Guild favour" (its
// starport prices kGuildDiscountPercent lower, the frigate due after kGuildDeliveryPercent of starportFrigateDelay) and
// "Imperial tribute" (with at least one Imperial palace, kImperialTributeAmount credits every kImperialTributePeriod ticks,
// paid as cash like a refund; several palaces pay the same). Period: a multiple of 8 (one side per tick updates).
inline constexpr int kGuildDiscountPercent = 25;
inline constexpr int kGuildDeliveryPercent = 70;
inline constexpr std::uint32_t kImperialTributePeriod = 240;
inline constexpr std::int32_t kImperialTributeAmount = 70;
// Building template SpecialBehavior values used by the model.
namespace building_behaviour {
constexpr int kOutpost = 1, kConstructionYard = 2, kRefinery = 4, kSilo = 5, kRepairPad = 6, kLightFactory = 7,
              kHeavyFactory = 8, kStarport = 13, kWall = 14, kConcrete = 15, kTurret = 16;
}

// GroupIDs table (Templates.bin groupIds[86], @0x6d60d8 in the exe; names from D2kEditor
// game_lists.ini). Indexes used by the economy/production code.
namespace group_ids {
constexpr int kBarracksQueue = 1, kWorQueue = 2, kLightFactoryQueue = 3, kHeavyFactoryQueue = 4, kHiTechQueue = 5,
              kAtHiTechQueue = 6, kRefinery = 7, kAtreidesPalace = 10, kHarkonnenPalace = 11, kOrdosPalace = 12,
              kFrigate = 14, kMcv = 15, kHarvester = 16, kCarryall = 17, kSaboteur = 20, kFremen = 21,
              kHarvesterUnload = 64, kHarvesterDust0 = 65, kRefineryProcessing = 80;
}

// The original's battlefield view size at its default 640x400 resolution (BattleFieldWidth =
// GameWidth - SideBarWidth, BattleFieldHeight = GameHeight - _OptionsBarHeight). The model reads
// it in one place, CSide_46CF10 (ornithopter strike entry point); our view size never feeds the
// simulation, so the original default is used for determinism.
constexpr int kBattleFieldWidth = 480, kBattleFieldHeight = 380;

// Production progress runs 0..kBuildDone (0x5a00) for buildings, units and upgrades.
constexpr int kBuildDone = 0x5a00;

enum class RepairGroup { Buildings, Vehicles };

enum class UnitState : std::int32_t {
    Dummy = 0, None = 1, Idle = 2, Guarding = 3, AttackingUnit = 4, AttackingBuilding = 5,
    AttackingTile = 6, Moving = 7, LeavingBuilding = 8, MovingAway = 9, AttackingTileOnRoute = 10,
    MovingToHarvest = 11, Harvesting = 12, MovingToRefinery = 13, EnteringRefinery = 14,
    UnloadingSpice = 15, LeavingRefinery = 16, Dead = 17, AwaitingAirlift = 18, Airlifted = 19,
    Invalid = 20, FlyingDown = 21, FlyingUp = 22, Infiltrating = 23, MovingToRepairPad = 24,
    Repairing = 25, LeavingRepairPad = 26, Wandering = 27, Eating = 28, Sleeping = 29,
    Deploying = 30, Selfdestruct = 31, Thumpering = 32, State33 = 33,
};

// Object kinds of a CSide pool slot (slot +0x90).
enum class SlotKind : std::uint8_t { Free = 0, Unit = 1, Building = 2, Bullet = 3, Explosion = 4 };

// "Unit movement: Modern" (not original; modern_move.cpp, docs/modern-movement.md): the state of
// a ground vehicle driven by the free-angle mover. Pure integers. Saved only in the world
// section's modern tail (World::modernMovement()), so Original games save and hash as before.
constexpr int kModernWaypoints = 16;
struct ModernMotion {
    std::int32_t heading = -1;          // body heading, 65536 per turn, 0 = north, clockwise; -1 = take it from facing
    std::int32_t speed = 0;             // 16.16 px per tick along the heading
    std::int32_t lastX = 0, lastY = 0;  // position after the last modern step (moved by someone else = restart)
    std::int32_t goalX = 0, goalY = 0;  // 16.16 px: end of the current plan (centre of the goal tile)
    std::int16_t goalTileX = -1, goalTileY = -1;  // the target tile the plan was made for (-1 = no plan)
    std::array<std::uint16_t, kModernWaypoints> wpX{}, wpY{};  // corner tiles of the string-pulled path (16 bits: large maps; the save keeps the low bytes in place, the high bytes in the LRGE tail)
    std::uint8_t wpCount = 0, wpIndex = 0;
    std::uint16_t stall = 0;    // ticks stopped short of the goal by another unit
    std::uint16_t repath = 0;   // ticks before a changed target may be re-planned
    std::uint8_t flags = 0;     // ModernMotion::k*
    static constexpr std::uint8_t kStopping = 1;    // braking to a stop wherever it is (target = own cell)
    static constexpr std::uint8_t kPartial = 2;     // the plan ends short of the goal (re-plan at its end)
    static constexpr std::uint8_t kAvoidUnits = 4;  // the plan routes round the vehicles that were in the way
    static constexpr std::uint8_t kYield = 8;       // pulling over for a vehicle met head-on: the plan (kPartial)
                                                    // ends on a free cell off its lane, waits there (stall
                                                    // counts the wait), then re-plans to the target
};

// The 0x94-byte Unit object (offsets in comments). Defaults are the zero wipe of a freed slot.
struct Unit {
    bool alive = false;  // slot currently holds a unit (not original; kind == Unit)
    int index = -1;      // +0x8C MyIndex (slot 0..999)
    int side = 0;
    int type = 0;        // +0x18 template index

    std::uint32_t speed = 0;      // +0x00 16.16 px/tick for the current tile step
    std::int32_t health = 0;      // +0x04
    std::uint32_t flags = 0;      // +0x08
    int enemyIndex = kNoIndex;    // +0x0C
    UnitState state = UnitState::Dummy;     // +0x10
    UnitState oldState = UnitState::Dummy;  // +0x14
    bool selected = false;                  // +0x19
    std::uint8_t turnDelay = 0, turretTurnDelay = 0, reloadDelay = 0;  // +0x1A/+0x1B/+0x1C
    // +0x1D flicker: set to 7 when the player orders an attack on this unit (SetUnitToFlicker
    // 0x49f310); the original decrements it once per DRAWN frame (Display list 0x428e30).
    std::uint8_t flicker = 0;
    int animFrame = 0;                     // +0x1E CurrentAnimFrame (u8)
    int animType = 0;                      // +0x20 CurrentAnimType
    std::uint8_t lying = 0;                // +0x24
    std::uint8_t animDelay = 0;            // +0x25 (infantry anim counter / worm sleep / harvest delay)
    int enemySide = 0;                     // +0x26
    std::uint8_t smokeTimer = 0;           // +0x27 damaged-vehicle smoke (set by DamageTiles)
    std::uint8_t groupId = 0xFF;           // +0x28
    std::uint8_t byte29 = 0;               // +0x29 (spice load / misc counter)
    std::uint8_t lastAttacked = 0xFF;      // +0x2A ticks/8 since last attacked
    std::uint8_t lastFired = 0xFF;         // +0x2B
    std::uint8_t lastMoved = 0xFF;         // +0x2C ticks/8 at the same tile (UNCERTAIN)
    std::uint8_t deadStateTimer = 0;       // +0x2F
    std::uint8_t attackerSide = 0xFF;      // +0x30
    std::uint8_t stealthTimer = 0;         // +0x31
    int attackerIndex = kNoIndex;          // +0x32

    std::int32_t posX = 0, posY = 0, posZ = 0;  // +0x34/+0x38/+0x3C 16.16 pixels
    std::int32_t stepTargetX = 0, stepTargetY = 0;  // +0x40/+0x44 pixel target of the step
    int targetX = 0, targetY = 0;               // +0x48/+0x49 destination tile
    int blockFromX = 0, blockFromY = 0;         // +0x4A/+0x4B tile the unit occupies
    int blockToX = 0, blockToY = 0;             // +0x4C/+0x4D next tile
    std::uint8_t posStepsMax = 0, posSteps = 0;  // +0x4E/+0x4F
    int rememberX = 0, rememberY = 0;           // +0x50/+0x51 guard post / saved target
    int cellspotTo = 0, cellspotFrom = 0;       // +0x52/+0x53 infantry sub-cell 0..4
    int facing = 0;                             // +0x54 body 0..31
    int facingTurret = 0, facingTurretTarget = 0;  // +0x55/+0x56
    int refineryIndex = kNoIndex;               // +0x58
    int repairPadIndex = kNoIndex;              // +0x5A
    // +0x5C/+0x68, stored reversed. Bytes in the original; 16 bits here for maps above 255 (the save keeps the low
    // bytes in place and the high bytes in the large-map tail, docs/large-maps.md).
    std::array<std::uint16_t, kRouteLength> routeX{}, routeY{};
    int routeSteps = 0;                         // +0x74
    int routeMode = 0;                          // +0x75 0..3
    int routeTotalSteps = 0;                    // +0x76 (u16)
    int routeRetryDelay = 0;                    // +0x78 (u16)
    bool routeBlocked = false;                  // +0x7A "blocked last time"
    std::uint8_t byte2E = 0;                    // +0x2E delivery index of a delivered unit / deviation timer
    std::uint8_t oldSide = 0;                   // +0x2D side a deviated unit (flag 0x1000) returns to
    // Community event system (1.06p+, game/mission_ext.cpp): +0x0E Tag, +0x0F PrevWasSelected
    // (padding bytes in vanilla; always 0 for vanilla missions).
    std::uint8_t tag = 0;
    bool prevSelected = false;
    // Not original: gameTicks() when addUnit filled this slot. With the slot index it identifies the unit across slot
    // reuse (the players' own control groups in multiplayer, render/control_groups.hpp). Saved only in the multiplayer
    // tail (v12); 0 after loading a single-player save or an older one (nothing in single player reads it).
    std::uint32_t bornTick = 0;
    ModernMotion mm;  // not original: Modern movement only (see ModernMotion)
    std::uint32_t promotionTick = 0;  // brief local cue, cleared on load
    std::uint64_t experience = 0;     // value destroyed, only in the optional v27 tail

    int tileX() const { return fixToTile(posX); }
    int tileY() const { return fixToTile(posY); }
};

struct Building {
    bool alive = false;  // slot currently holds a building (not original)
    int index = -1;      // +0x42 / slot index
    int side = 0;        // +0x40 MySide
    int type = 0;        // +0x34 template index
    std::int32_t posX = 0, posY = 0;  // +0x00/+0x04 16.16
    int attackTileX = 0, attackTileY = 0;  // +0x14/+0x15 (state 6)
    int tileX = 0, tileY = 0;         // +0x16/+0x17 MinX/MinY
    int maxX = 0, maxY = 0;           // +0x18/+0x19
    int wallFrame = 0;                // +0x20
    int facing = 0;                   // +0x21 turret facing 0..31
    std::int32_t health = 0;          // +0x24
    std::uint32_t flags = 0;          // +0x28
    int enemyIndex = kNoIndex;        // +0x2C
    int state = 2;                    // +0x30 (2 normal, 4/5/6 attacking, 17 dead)
    bool selected = false;            // +0x35
    std::uint8_t turretTurnDelay = 0, reloadDelay = 0;  // +0x36/+0x37
    std::uint8_t flicker = 0;         // +0x38 (SetBuildingToFlicker 0x49f320 = 7; renderer decrements)
    std::uint8_t deadTimer = 0;       // +0x3b set to 30 by DestroyBuilding, counts down in state 17
    int enemySide = 0;                // +0x3C
    std::uint8_t smokeTimer = 0;      // +0x3d damage smoke (UpdateBuilding, BUILEXP.BIN points)
    std::uint8_t buildupCounter = 0;  // +0x3e build-up (counts up) / sell (counts down); frame = /3
    std::uint8_t animCounter = 0;     // +0x3f animation overlay; frame = animCounter / animationSpeed
    std::uint8_t lastAttacked = 0xFF; // +0x41
    std::uint32_t buildupTick = 0;    // +0x44 gGameTicks when the build-up / sell animation started
    std::uint32_t timeAdded = 0;      // +0x48
    std::uint32_t smokeBits = 0;      // +0x4c which smoke points are active (bit i)
    std::uint8_t attackerSide = 0xFF; // +0x50
    int attackerIndex = kNoIndex;     // +0x52
    // Community event system (mission_ext.cpp): +0x0E Tag, +0x0F PrevWasSelected, +0x3A
    // SpecialPurpose (unused by the vanilla model).
    std::uint8_t tag = 0;
    bool prevSelected = false;
    std::uint8_t specialPurpose = 0;
};

inline bool isSite(const Building& b) { return (b.flags & building_flags::kSite) != 0; }
inline std::uint32_t siteProgress(const Building& b) { return b.buildupTick & 0xFFFF; }  // 0..kBuildDone
inline std::uint32_t siteStep(const Building& b) { return b.buildupTick >> 16; }         // of the last tick, 0 = the work stands
// The health of a building without damage: all of it, or what a site has at its progress (a tenth when it is begun).
inline std::int32_t wholeHealth(std::int32_t hitPoints, std::int64_t progress) {
    const std::int64_t start = hitPoints / 10 > 1 ? hitPoints / 10 : 1;
    return static_cast<std::int32_t>(start + (hitPoints - start) * progress / kBuildDone);
}
inline std::int32_t wholeHealth(const Building& b, std::int32_t hitPoints) {
    return isSite(b) ? wholeHealth(hitPoints, siteProgress(b)) : hitPoints;
}

// The Bullet object (projectile in flight; offsets of the original 0x94-byte slot).
struct Bullet {
    bool alive = false;  // slot currently holds a bullet (not original)
    int index = -1;      // slot index
    int side = 0;        // +0x1A MySide
    std::int32_t moveSteps = 0;    // +0x00 ticks of flight left
    std::uint32_t flags = 0;       // +0x04 weapon_flags (copied from the weapon)
    std::int32_t speedX = 0, speedY = 0;  // +0x08/+0x0C 16.16 px per tick (straight flight)
    std::uint32_t speed = 0;       // +0x10 weapon projectileSpeed (16.16)
    int firerIndex = kNoIndex;     // +0x14 unit/building of `side` that fired (kNoIndex once dead)
    int homingIndex = kNoIndex;    // +0x16 homing target unit
    int type = 0;                  // +0x18 weapon index
    int homingSide = -1;           // +0x19 (signed char; -1 = none)
    std::uint8_t byte1B = 0;       // +0x1B weapon byte 19 (unused by the vanilla model)
    std::uint16_t targetX = 0, targetY = 0;  // +0x1C/+0x1E target in pixels (u16 like the original)
    std::int32_t delay = 0;        // +0x20 ticks before it starts; not drawn while non-zero
    std::int32_t posX = 0, posY = 0, posZ = 0;  // +0x24/+0x28/+0x2C 16.16 px; PosZ = height
    std::int32_t fallSpeed = 0;    // +0x34 vertical speed (arc / falling)
    int animFrame = 0;             // +0x44 frame of projectile art
    int dir = 0, prevDir = 0;      // +0x45/+0x46 homing direction in projectile-art steps
    std::uint8_t tag = 0;          // community event system Tag (mission_ext.cpp)
    // Snapshot when launched. Promotion or loss of the source has no effect in flight.
    std::uint8_t damageBonus = 0, rangeBonus = 0;
};

// The Explosion object (animation; also muzzle flashes, smoke, debris puffs).
struct Explosion {
    bool alive = false;  // slot currently holds an explosion (not original)
    int index = -1;
    int side = 0;
    int type = 0;                  // +0x00 explosion / animation art index
    int frame = 0;                 // +0x01 animation frame (muzzle flash: the shooter's facing)
    std::uint8_t delay = 0;        // +0x02 ticks to the next frame (blink: step 0..7)
    std::uint32_t flags = 0;       // +0x04 explosion_flags
    int unitIndex = kNoIndex;      // +0x08 associated unit of `side`: freed when it dies
    std::int32_t posX = 0, posY = 0, posZ = 0;  // +0x0C/+0x10/+0x14 16.16 px
    std::int32_t driftX = 0, driftY = 0;        // +0x30/+0x34 (explosion_flags::kDrift)
    std::uint8_t tag = 0;                       // community event system Tag (mission_ext.cpp)
};

// One production slot (CSide +0x2651c building, +0x26530 units[10] stride 0x14, +0x265f8 upgrade).
struct ProductionSlot {
    int type = -1;                    // +0x00 (s16) unit / building template, -1 = empty
    std::uint16_t progress = 0;       // +0x02 0..kBuildDone
    std::uint16_t prevProgress = 0;   // +0x04
    float costAccum = 0;              // +0x08 float sum of the per-tick cost fractions
    std::int32_t paid = 0;            // +0x0C credits deducted so far
    bool onHold = false;              // +0x10
    bool placing = false;             // building slot +0x11 (0x2652d), cleared on pick/place
};

// Extended unit queue entry (NOT ORIGINAL; re/notes/economy.md §10): a run of clicks on one type.
// Side::autoQueue lists the runs in click order (a type may have several runs: a, b, a builds a, b, a;
// GitHub issue #24); the runs of one factory group (unit prereq1BuildingGroup, the original's
// one-unit-per-group rule) form that factory's queue. `remaining` counts units not yet started
// (the one in the group's ProductionSlot is not included). The original extended-queue
// toggle replaces a type's runs. Each cycle click adds a separate recurring turn.
inline constexpr int kAutoInfinite = -1;
inline constexpr int kAutoCycle = -2;
inline constexpr int kAutoServing = -3;  // this turn's unit is on the factory floor
inline constexpr int kAutoMaxCount = 99;
struct AutoBuildEntry {
    int type = -1;
    int remaining = 0;
    bool repeating() const { return remaining == kAutoInfinite || remaining == kAutoCycle || remaining == kAutoServing; }
};

// One active line per producing building, sorted by building slot. Only
// non-empty lines exist. Palaces always retain their own shared slots.
struct FactoryQueue {
    int factory = kNoIndex;
    ProductionSlot head;
    std::vector<AutoBuildEntry> runs;
};

// Carryall pickup queue entry (CSide +0x2660c, stride 0x14, 32 entries; CSide__AddToQueue 0x46cd00).
struct PickupEntry {
    int x = 0, y = 0;                 // +0x00/+0x01 where the unit waits (its BlockFrom)
    int destX = 0, destY = 0;         // +0x02/+0x03 where it wants to go (its Target)
    static constexpr int kReturnFlight = 101;  // optional Repair Pad flag. Other requests use 1 or 100
    static constexpr int kReturningHome = 102; // flag no longer safe
    bool repairFlight() const { return priority == kReturnFlight || priority == kReturningHome; }
    int priority = 0;                 // +0x04
    int state = 0;                    // +0x05 0 free, 1 waiting, 2 carryall assigned, 3 cancelled, 4 carried
    int unitIndex = kNoIndex;         // +0x06
    int carryallIndex = kNoIndex;     // +0x08
    std::uint32_t waitTicks = 0;      // +0x0C (counted every 8th tick, gives up after 0x4f)
    UnitState origState = UnitState::None;  // +0x10 state to return to
};

// Carryall/frigate delivery (CSide +0x262ec, stride 0x38, 10 entries).
struct Delivery {
    int x = 0, y = 0;                 // +0x00/+0x01 drop tile
    bool started = false;             // +0x02 carryall sent
    bool active = false;              // +0x03
    std::uint32_t time = 0;           // +0x04 gGameTicks at which to send it
    std::array<std::uint8_t, 40> units{};  // +0x08 unit types, 0xFF end, 0xFE delivered
    int type = 0;                     // +0x35 1 carryall, 2 starport frigate
    int deployAction = 0;             // +0x36 4 = free harvester (no reinforcement speech)
    std::uint8_t tag = 0;             // community patch: Tag given to the delivered units (delivery-tag.c)
    // Not original (cheat reinforcements): map edge the carryall enters from, 0 north, 1 east,
    // 2 south, 3 west; -1 = the nearest edge to the drop tile (Carryall_GetEntryPoint).
    std::int8_t entryEdge = -1;
    bool veteranDrop = false;  // the Emperor's palace squad, distinct from scripted reinforcements
};

// Pool links of one CSide slot (+0x7C next, +0x80 prev, +0x90 kind).
struct ObjectLink {
    int next = -1, prev = -1;
    SlotKind kind = SlotKind::Free;
};

struct Side {
    int id = 0;
    int house = -1;                   // +0x24253 fHouseID
    std::int32_t cash = 0;            // +0x2425C CashReal
    std::int32_t spice = 0;           // +0x24254 SpiceReal (stored spice; counts as credits)
    std::int32_t maxStorage = 0;      // +0x24258 2000 per refinery + 1500 per silo
    std::int32_t cashDrip = 0;        // +0x24260 pending cash change, paid out gradually
    std::int32_t spiceDrip = 0;       // +0x24264 pending spice change
    int techLevel = 0;                // NetPlayersTechLevel
    std::uint32_t startingCredits = 0; // NetPlayersStartingCredits (.MIS; event 8 "Set Cash")
    bool participates = true;         // +0x24250 (CreateSide sets 1 for all 8)

    // Slot arrays indexed by object index; a slot holds one kind of object (see links[]).
    std::vector<Unit> units;
    std::vector<Building> buildings;
    std::vector<Bullet> bullets;
    std::vector<Explosion> explosions;

    // CSide object pool (CSide::Init 0x46b990, AllocObject 0x46bd40, LinkObject 0x46bd60,
    // FreeObject 0x46bdb0): one LIFO free list over all 1000 slots (first allocation = 999)
    // and per-kind doubly linked lists in insertion order (update order follows them).
    // kObjectsPerSide entries (more when the pool grew: "Unit limit: Unlimited").
    std::vector<ObjectLink> links;
    int firstUnit = -1, lastUnit = -1, firstBuilding = -1, lastBuilding = -1;
    int firstBullet = -1, lastBullet = -1, firstExplosion = -1, lastExplosion = -1;
    std::vector<int> freeList;  // top = back()

    // Statistics / counters kept by the model.
    int unitsBuilt = 0, buildingsBuilt = 0, unitsLost = 0, buildingsLost = 0;
    int unitsKilled = 0, buildingsKilled = 0;  // by this side (+0x24c90 / +0x24c94)
    int harvesterCount = 0, carryallCount = 0;
    std::array<int, formats::kMaxUnitTypes> unitsBuiltPerType{}, unitsExistPerType{}, unitsLostPerType{};
    std::array<int, formats::kMaxBuildingTypes> buildingsBuiltPerType{};
    std::array<int, formats::kMaxBuildingTypes> buildingsExistPerGroup{};
    std::array<int, 11> primaryBuilding{};  // +0x26098.. per behaviour (ModelAddBuilding step 5)

    // Power (FUN_0046ca00): output of the producers (scaled by health, +200 base when any),
    // demand of the consumers (+200), percent = output * 100 / demand (200 when no demand).
    std::uint32_t powerOutput = 0, powerDemand = 0, powerPercent = 0;  // +0x245a8/+0x245ac/+0x245b0
    std::uint32_t powerPercentPrev = 0;                                // +0x245b4 (for the power sounds)
    std::int32_t spiceHarvested = 0;                                   // +0x2477c statistic
    // Sidebar (CSide__UpdateBuildingAndUnitIconsAndBaseBoundaries 0x46be50).
    std::array<std::uint8_t, formats::kMaxBuildingTypes> buildable{};  // +0x24718 sticky per template
    std::array<std::uint8_t, formats::kMaxBuildingTypes> upgrades{};   // +0x24544 level per building group
    std::vector<int> buildingIcons, unitIcons;                         // +0x260bc / +0x261b4 template indexes
    std::uint64_t prevBuildingIcons = 0, prevUnitIcons = 0;            // +0x260b8 / +0x261b0 (fixed 64-bit: saved, and in the sync hash - the same on 32-bit ABIs)
    int baseMinX = 0, baseMinY = 0, baseMaxX = 0, baseMaxY = 0;        // +0x262ea/+0x262e8/+0x262eb/+0x262e9
    // Production.
    ProductionSlot buildingQueue;                                      // +0x2651c
    std::array<ProductionSlot, 10> unitQueue{};                        // +0x26530 (one per factory kind)
    ProductionSlot upgradeQueue;                                       // +0x265f8 (type = template)
    std::vector<AutoBuildEntry> autoQueue;                             // not original: extended unit queue
    // Carryalls.
    std::array<PickupEntry, 32> pickup{};                              // +0x2660c
    int pickupCount = 0;                                               // +0x2688c queue length in use
    int carryallsAlive = 0;                                            // +0x2688d
    std::array<Delivery, 10> deliveries{};                             // +0x262ec
    // Starport (re/notes/starport.md): unit list, prices/stock upkeep (FUN_0046e7a0 /
    // FUN_0046ddc0), the order being assembled and the frigate in flight.
    std::array<int, 8> starportTypes{};                                // +0x262a8 (-1 = none)
    std::array<int, formats::kMaxUnitTypes> starportPrice{}, starportStock{}, starportOrdered{};  // +0x24448/+0x24358/+0x24268
    std::uint32_t starportPriceTimer = 0, starportStockTimer = 0;      // +0x24538/+0x2453c
    std::int32_t starportSpent = 0;   // +0x24540 credits paid for the picked units (refund on loss)
    bool starportPurchasePending = false;  // +0x262a4 purchase order queued (blocks further picks)
    bool starportFrigateBusy = false;      // +0x262a5 order sent / frigate on its way
    int frigateSpeech = 0;            // unused (the speech queue's repeat guard does it); kept for savegame
    bool starportInitialised = false;                                  // not original

    void initPool();                   // CSide::Init
    // -1 when the pool is exhausted (CSide::AllocObject returns null); `grow` (Unlimited, not
    // original): a full pool first grows by kPoolGrowStep slots up to kMaxObjectsUnlimited.
    int allocObject(bool grow = false);
    bool canAllocate(bool grow) const { return !freeList.empty() || (grow && poolSize() < kMaxObjectsUnlimited); }
    void reservePool(int slots);       // capacity for `slots` (no reallocation while growing)
    int poolSize() const { return static_cast<int>(links.size()); }
    void linkObject(int index, SlotKind kind);
    void freeObject(int index);
    int nextObject(int index) const { return links[index].next; }
};

// Crate / spice bloom record (gCrates 0x517b98, stride 12, 30 records; re/notes/crates.md).
// Cells holding an active record have cell_flags::kCrate. Renderer: draw active records at
// (x, y); `image` is the frame offset of the crate art (spice blooms 4..7 as they grow).
struct Crate {
    std::uint16_t x = 0, y = 0;   // +0/+1 tile (bytes in the original; 16 bits for maps above 255)
    std::uint8_t type = 0;        // +2: 0 cash, 1 explosion, 2 reveal map, 3 shroud map, 4 units,
                                  //     5 stealth; 7..10 spice bloom stages (7 = new, 10 = ripe)
    bool active = false;          // +3
    std::uint8_t image = 0;       // +4 crate image (blooms: 4 + stage)
    std::uint8_t respawns = 0;    // +5 bloom regrowths left (RecycleCrate)
    std::uint32_t timer = 0;      // +8 ticks left (crates vanish, blooms grow / respawn)
};
constexpr int kMaxCrates = 30;

// Pixel particle (0x6b9920, 4096 records of 24 bytes; FUN_0045d440 clear, FUN_0045d460 add,
// FUN_0045d4f0 per-tick update, Display__DrawParticles 0x45d550). Only the sandworm's sand
// spray (Worm_SpawnSandParticles 0x45d730) creates them; they are render-only (no rand).
// The colour is the tileset pixel under the worm darkened to 85 % (FUN_0045d650); the game has
// no tileset pixels, so the record keeps the tile and pixel and the renderer resolves it.
struct Particle {
    float x = 0, y = 0;        // +0/+4 world pixels
    float vx = 0, vy = 0;      // +8/+0xc per tick
    std::uint32_t life = 0;    // +0x10 ticks left
    std::uint16_t tile = 0;    // colour source (+0x14 holds the 16-bit colour in the original)
    std::uint8_t tilePx = 0, tilePy = 0;
    bool active = false;       // +0x16
};
constexpr int kMaxParticles = 0x1000;

struct Cell {
    std::uint16_t tile = 0;     // +0 tileset tile
    std::uint32_t flags = 0;    // +4 (cell_flags)
    std::uint8_t shroud = 0x11; // +8 local player's shroud
    std::uint8_t damage = 0;    // +9 terrain damage
    // Not in the original (it walks the owner's building list): which building occupies this
    // solid tile, kept for the renderer's wall linking. -1 = none.
    std::int16_t buildingSide = -1, buildingIndex = -1;

    int spice() const { return static_cast<int>((flags & cell_flags::kSpiceMask) >> cell_flags::kSpiceShift); }
    int owner() const { return static_cast<int>(flags & cell_flags::kOwnerMask); }
    int terrain() const { return static_cast<int>(flags >> cell_flags::kTerrainShift); }
};

// Original (uncropped) frame size of an image, TImage +0x19 / +0x1a (re/notes/rendering.md §0).
struct ArtSize {
    std::uint8_t height = 0, width = 0;
    int yoff = 0;  // TImage +0x0c hotspot Y (buildings: uncropped height minus the cropped top rows)
};
// Building art frame sizes the model reads from the loaded images: DestroyBuilding (debris
// origin), UpdateBuilding (smoke points) and the turret muzzle flash. Indexed like the
// original tables: base[art] (0x6e5880), normal[art * 32 + frame] (0x6e5c40). Optional: when
// absent or zero, the template's artWidth/artHeight are used instead.
struct BuildingArtSizes {
    std::vector<ArtSize> base;
    std::vector<ArtSize> normal;
};

// Static game rules shared by the world (loaded once from bin/).
// Map rules added by the community patches (1.06p+, ref/dune2000-sp-patches rules.ini.c),
// read from rules.ini and the mission .ini [Vars] (platform/mission_ini.*). The defaults are
// the patch's, which equal the original behaviour. Only the rules the model implements are
// here (docs/community-campaigns.md lists the others).
struct RulesExt {
    bool infiniteSpice = false;                     // InfiniteSpice: a level-3 spice cell is never thinned (0x4995a5)
    bool buildingsAlwaysNeedPrerequisites = false;  // buildable flags reset every update (0x46bfea)
    std::uint32_t guardModeRadius = 192;            // guard-mode chase radius in px (0x498ce0)
    std::uint32_t costPercentageEasy = 75, costPercentageHard = 125;          // GetDifficultyCostPercentage
    std::uint32_t buildSpeedPercentageEasy = 125, buildSpeedPercentageHard = 75;  // ..BuildSpeedPercentage
    bool returnCreditsToSpiceStorage = false;       // refunds go to spice storage first (return-credits-to-spice-storage.c)
    std::uint8_t infantryReleaseLimit = 4;          // max infantry from a destroyed/sold building (release-infantry.c)
    std::uint8_t infantryReleaseChance = 5;         // retries per infantry (max retries = limit * chance)
    bool uncloakRemainingStealthUnit = true;        // UncloakRemainingStealthUnit in the main loop
    bool showNeutralBecomeHostileMsg = true;        // (message only; not modelled)
    bool intervalsAreOffByOneTick = true;           // extended Interval condition (event-conditions.c)
};

struct Rules {
    const formats::Templates* templates = nullptr;
    const formats::SpeedTable* speed = nullptr;
    const formats::ArmourTable* armour = nullptr;          // ARMOUR.BIN (needed for damage)
    const BuildingArtSizes* buildingArt = nullptr;         // optional, see above
    const std::vector<std::uint8_t>* buildingSmoke = nullptr;  // BUILEXP.BIN raw (100 x 0x21 bytes)
    const formats::Vars* vars = nullptr;                   // VARS.BIN; null = shipped defaults
    // bin/CIRCLES.BIN (680 bytes): shroud reveal masks for radius 0..7, (2r+1)^2 bytes each,
    // 0x00 = reveal, 0xFF = keep (gShroudCirclePtrs, loaded by Setup__LoadGraphicsFile).
    // Null = the same masks built in (shroud.cpp).
    const std::vector<std::uint8_t>* circles = nullptr;
    const RulesExt* ext = nullptr;  // null = the defaults (vanilla behaviour)
    bool unlimitedObjects = false;  // "Unit limit: Unlimited" (not original), see kMaxObjectsUnlimited
    // "Concrete: Not needed" (not original; World::noBuildingDecay): known before the map objects spawn, so the
    // mission / skirmish start lays no concrete and its buildings start at full health. Not saved (the World's
    // noBuildingDecay_ is); multiplayer takes the lobby bit instead (setMpRules).
    bool concreteNotNeeded = false;
    bool onSite = false;  // "Construction: On site" (not original; multiplayer takes the lobby bit instead)
    // srand seed of a mission (Game_Init 0x4470a0 seeds the campaign from the clock at every start and restart). The
    // platform layer gives it; 1 keeps tests and one-frame runs reproducible. A skirmish takes SkirmishSetup::seed.
    std::uint32_t seed = 1;
};

// --- Economy / production API types (see production.cpp and re/notes/economy.md) ---
struct SideEconomy {
    std::int32_t credits = 0;   // what the sidebar shows: CashReal + SpiceReal
    std::int32_t cash = 0, spice = 0, storage = 0;  // CashReal, SpiceReal, MaxStorage
    std::int32_t cashDrip = 0, spiceDrip = 0;       // pending (not yet paid out) changes
    std::uint32_t powerOutput = 0, powerDemand = 0, powerPercent = 0;
};
struct BuildOption {
    int type = -1;        // unit or building template index
    int group = -1;       // unit group / building group
    int cost = 0;         // difficulty-adjusted cost (w__GetUnitCost / GetBuildingCost)
    int iconFrame = -1;   // DATA.R16 frame: Templates::firstUnitIconFrame + type (units) or
                          // firstBuildingIconFrame + type (buildings)
    int upgradeLevel = 0; // upgrades only: current level of the group
};
// One starport slot (Display__DrawStarportSideBarMenu 0x427690 order: left/right, 4 rows).
struct StarportOption {
    int type = -1;        // unit template (house version), -1 = empty slot
    int iconFrame = -1;   // DATA.R16 sidebar icon
    int price = 0;        // current price (+0x24448)
    int stock = 0;        // units available (+0x24358, 0..5)
    int ordered = 0;      // picked into the current order (+0x24268)
    bool available = false;  // can be picked now: stock, no frigate on its way, < 6 picked (drawn bright)
};
struct QueueState {
    bool active = false;  // a type is queued in this slot
    int slot = -1;        // unit queue slot 0..9 (units only)
    int type = -1;
    int progress = 0;     // 0..kBuildDone
    int total = kBuildDone;
    float fraction = 0;   // progress / total
    int paid = 0;         // credits already deducted
    int cost = 0;         // full cost
    bool onHold = false;
    bool ready = false;   // progress == kBuildDone (buildings: ready to place)
    int factory = kNoIndex;  // independent producer, or the shared queue
};
// Extended unit queue state of one unit type (not original): count = units still to build
// including the one in production; infinite = repeats forever.
struct AutoQueueState {
    int count = 0;
    bool infinite = false;
    int position = -1;  // order among the queued types of its factory group (0 = next/current), -1 none
    int repeats = 0;    // number of turns in each cycle, including the current turn
};

// A sound the original would play this tick; src/game has no audio, the frontend plays them
// (re/notes/audio.md). `id` is a sound table index (template sound field) or -1 with `name`
// set for named sounds (S_MANDYING%d, mentat speech, ...).
//  - tileX >= 0: PlaySoundAt 0x46f540 (effect channels 1..5, pan/volume from the view).
//  - tileX < 0: QueueAudioToPlay 0x46f820 (the speech channel 0, one at a time, queued)
//    with its arguments `queue` / `throttle` / `priority`; `house` = PlayMentatSound
//    0x46f900 (the local player's house prefix S_/H_/O_ is prepended to `name`).
struct SoundEvent {
    int id = -1;
    const char* name = nullptr;
    int variant = 0;   // e.g. the %d of S_MANDYING%d
    int tileX = -1, tileY = -1;  // -1 = not positional
    bool house = false;          // PlayMentatSound: H_/O_/S_ + name by the local player's house
    bool queue = false;          // QueueAudioToPlay arg 2 (false: only while the queues are empty)
    int throttle = 0;            // arg 3: per-sample repeat guard in game ticks
    int priority = 0;            // arg 4: queue 0 / 1 (1 is played first)
    bool onScreen = false;       // the caller only plays it when (spotX, spotY) is inside the battlefield view
    bool unique = false;         // ... and not while the sample is already playing (FUN_0046f4f0)
    int spotX = -1, spotY = -1;  // onScreen: the map pixel that must be in view
    // Who hears it (not original; docs/multiplayer.md): -1 = whoever watches (world sounds),
    // else only the viewer playing that side (speech, "your unit" sounds). The model records an
    // event for every human side it concerns; the session plays those of its local side.
    int side = -1;
    // UNITREADY only (not original; presentation): the unit type that came out, so the session can hold the speech back
    // until its factory's whole order is done ("Unit ready announcement: When the order is complete",
    // World::unitOrderComplete). -1 = any other event.
    int unitType = -1;
    int factory = kNoIndex;  // independent production order, if any
};

// A shot (render-only output, not part of the model state): every bullet ModelAddBullet
// created, with its muzzle point and aim. Machine guns' bullets (speed 351 px/tick) are created
// and land within the same tick, so the frontend never sees them as objects; the Modern
// effects draw muzzle flashes and tracers from these instead. Kept for kShotEventTicks ticks.
struct ShotEvent {
    std::uint32_t tick = 0;  // gGameTicks when the bullet was created
    int side = 0, weapon = 0, delay = 0;
    int firer = 0xFFFF;      // firing unit / building slot (kNoIndex: none)
    int srcX = 0, srcY = 0, dstX = 0, dstY = 0;  // pixels
};
constexpr std::uint32_t kShotEventTicks = 16;

// A swallow is instantaneous. Like ShotEvent this short log bridges frames that straddle several
// ticks. Keep the pose by value before the unit changes state or its pool slot is reused.
struct WormMeal {
    std::uint32_t tick;
    int wormSide, wormIndex, x, y, facing;
    Unit victim;
    int maw = -1;  // slot of this meal's original mouth animation, if allocated
};

// Mission outcome for the local player (gWin / gLose).
enum class GameEnd { None, Won, Lost };

// An in-game text message queued by a mission event (event 17 "Show Message": QueueMessage
// of GetTextString(id) plus the S_CHATMSG sound). `textId` indexes the TEXT.UIB string table.
struct MissionMessage {
    int textId = 0;
    std::uint32_t tick = 0;  // gGameTicks when queued
};

// Community extended event system (1.06p+ .MIS of 143014 bytes; game/mission_ext.cpp,
// docs/extended-events.md). Raw 72-byte events / 28-byte conditions as in the file: the event
// flags (+0x2E), the condition fields used as internal state (val3 / val4 / arg1 / side) and the
// variables change while the mission runs.
struct ExtVariable {
    std::int32_t value = 0, oldValue = 0;
    std::uint32_t ticks = 0;   // gGameTicks of the last write (old value kept once per tick)
};
struct ExtMission {
    bool active = false;
    std::uint8_t housePair = 0;  // the two houses traded at start, for literal object filters (v40)
    std::vector<std::array<std::uint8_t, 72>> events;
    std::vector<std::array<std::uint8_t, 28>> conditions;
    std::vector<std::int32_t> next, elseIndex;     // gEventExtraData (block structure)
    std::array<ExtVariable, 256> vars{};           // gEventVariableArray
    std::int32_t tickRandom = 0;                   // tick_random_value (rand() once per tick)
    std::vector<std::uint16_t> backupTile;         // GameMapTileStruct back_up_tile_index per cell
    std::vector<std::uint32_t> tileAtr;            // _TileBitflags of the tileset (ChangeMapTile)
    std::int32_t exitCount = 0, breakCount = 0, continueCount = 0;  // 0 between ticks
};
// UI requests from extended events (not saved; the frontend consumes them).
struct ExtUiRequests {
    bool viewport = false;
    int viewportX = 0, viewportY = 0;  // map pixels, top-left (centred = false) or centre (true)
    bool viewportCentred = false;
    std::string music;                 // Play Music: file name, "*" = random track
};

// Lobby rules of a multiplayer game (World::setMpRules, game/lockstep.hpp MpStart::rules): every
// option that changes what the simulation does, set once by the host, the same for every peer.
namespace mp_rules {
inline constexpr std::uint32_t kModernMovement = 1u << 0;   // "Unit movement: Modern"
inline constexpr std::uint32_t kUnlimitedUnits = 1u << 1;   // "Unit limit" (Rules::unlimitedObjects, at construction)
inline constexpr std::uint32_t kRallyPoints = 1u << 2;      // factory rally points (SetRallyPoint orders)
inline constexpr std::uint32_t kExtendedQueue = 1u << 3;    // unit orders and Construction Yard backlog
inline constexpr std::uint32_t kAttackMove = 1u << 4;       // attack-move orders
inline constexpr std::uint32_t kUnlimitedOrders = 1u << 5;  // "Order limit": all selected units (else 64 as the original)
inline constexpr std::uint32_t kTacticalPause = 1u << 6;    // pause requests (frontend / network layer)
inline constexpr std::uint32_t kBuildTopRow = 1u << 8;     // "Build on the top row of the map" (issue #28)
inline constexpr std::uint32_t kStarportRetry = 1u << 7;    // "Starport: retry blocked deliveries" (PR #44)
inline constexpr std::uint32_t kModernAi = 1u << 9;         // "AI: Modern" (staged massed attacks, ai_modern.cpp)
inline constexpr std::uint32_t kWallRepair = 1u << 10;      // "Wall repair" (Wolfblade / TAK02, Discord)
// "Starport order limit" (Duke Falcon, forum.dune2k.com): a 3-bit value in bits 11..13, the index into
// kStarportLimits (0 = 6, the original, so a lobby without the rule keeps rules == 0 there).
inline constexpr int kStarportLimitShift = 11;
inline constexpr std::uint32_t kStarportLimitMask = 7u << kStarportLimitShift;
// "6 per starport" (0.0.7; builds on Duke Falcon's request, forum.dune2k.com; World::starportOrderCap(side)): index 5,
// the limit value kStarportPerStarport (255: one byte in the saves).
inline constexpr int kStarportPerStarport = 255;
inline constexpr int kStarportLimitCount = 6;
inline constexpr int kStarportLimits[kStarportLimitCount] = {6, 10, 15, 20, 0, kStarportPerStarport};  // 0 = Unlimited
// The limit a rules word carries (6 / 10 / 15 / 20 / 0 = Unlimited / 255 = 6 per starport; an unknown index reads as
// the original 6).
constexpr int starportLimitOf(std::uint32_t rules) {
    const std::uint32_t i = (rules & kStarportLimitMask) >> kStarportLimitShift;
    return i < kStarportLimitCount ? kStarportLimits[i] : 6;
}
// The rules word with that limit (any other value -> 6).
constexpr std::uint32_t withStarportLimit(std::uint32_t rules, int limit) {
    std::uint32_t i = 0;
    for (std::uint32_t k = 0; k < kStarportLimitCount; ++k)
        if (kStarportLimits[k] == limit) i = k;
    return (rules & ~kStarportLimitMask) | (i << kStarportLimitShift);
}
// "Last enemy units: Ignore harvesters" (owner 2026-12-09; World::ignoreLastHarvesters).
inline constexpr std::uint32_t kIgnoreLastHarvesters = 1u << 14;
// "Worms eat thumpers" (X3M, Discord 2026-12-05; World::wormsEatThumpers).
inline constexpr std::uint32_t kWormsEatThumpers = 1u << 15;
// "Enemy strength" (co-op only; the owner 2026-12-09, after strategyfun and MrChaser's co-op stream;
// World::coopScaleEnemies): a 2-bit value in bits 16..17, 0 = Normal (the scaling before the rule: only "Own base"),
// 1 = Co-op (scaled), 2 = Hard co-op. Versus and single player ignore it.
inline constexpr int kEnemyStrengthShift = 16;
inline constexpr std::uint32_t kEnemyStrengthMask = 3u << kEnemyStrengthShift;
inline constexpr int kEnemyNormal = 0, kEnemyCoop = 1, kEnemyHardCoop = 2;
constexpr int enemyStrengthOf(std::uint32_t rules) {
    const std::uint32_t v = (rules & kEnemyStrengthMask) >> kEnemyStrengthShift;
    return v <= 2 ? static_cast<int>(v) : kEnemyNormal;
}
constexpr std::uint32_t withEnemyStrength(std::uint32_t rules, int level) {
    const std::uint32_t v = level >= 0 && level <= 2 ? static_cast<std::uint32_t>(level) : 0u;
    return (rules & ~kEnemyStrengthMask) | (v << kEnemyStrengthShift);
}
// "Free harvester when none left" (Module and TAK02, Discord #suggestions 2026-12-09; World::freeHarvester).
inline constexpr std::uint32_t kFreeHarvester = 1u << 18;
// "Transfers to allies" (strategyfun and MrChaser, YouTube co-op stream; the owner; World::orderGiveUnits /
// orderSendCredits, game/transfer.cpp): a 2-bit value in bits 19..20, 0 = Off (no rule word from before it allows
// a transfer), 1 = Units, 2 = Units + credits. Human gifts require human allies. A Modern bot may also answer an aid request.
inline constexpr int kTransfersShift = 19;
inline constexpr std::uint32_t kTransfersMask = 3u << kTransfersShift;
inline constexpr int kTransfersOff = 0, kTransfersUnits = 1, kTransfersAll = 2;
constexpr int transfersOf(std::uint32_t rules) {
    const std::uint32_t v = (rules & kTransfersMask) >> kTransfersShift;
    return v <= 2 ? static_cast<int>(v) : kTransfersOff;
}
constexpr std::uint32_t withTransfers(std::uint32_t rules, int level) {
    const std::uint32_t v = level >= 0 && level <= 2 ? static_cast<std::uint32_t>(level) : 0u;
    return (rules & ~kTransfersMask) | (v << kTransfersShift);
}
inline constexpr std::uint32_t kInfantryTurns = 1u << 21;  // start moving while turning on foot
inline constexpr std::uint32_t kVeterancy = 1u << 22;
inline constexpr std::uint32_t kFactoryQueues = 1u << 23;
// "Concrete: Not needed" (first "Building decay: Off"; Slon, Discord; World::noBuildingDecay): full health without concrete,
// no decay, no concrete in the build lists, none laid automatically.
inline constexpr std::uint32_t kNoBuildingDecay = 1u << 24;
// "Firing on the move: On" (Slon, Discord; World::fireOnTheMove): turreted vehicles fire while driving.
inline constexpr std::uint32_t kFireOnTheMove = 1u << 25;
// "Build speed" (DaveKing12345, GitHub #86; World::buildSpeedPercent): a 2-bit value in bits 26..27, the index into
// kBuildSpeeds (0 = Original 100 %, so a lobby without the rule keeps rules == 0 there).
inline constexpr int kBuildSpeedShift = 26;
inline constexpr std::uint32_t kBuildSpeedMask = 3u << kBuildSpeedShift;
inline constexpr int kBuildSpeeds[4] = {100, 150, 200, 300};  // percent of the original production speed
constexpr int buildSpeedOf(std::uint32_t rules) { return kBuildSpeeds[(rules & kBuildSpeedMask) >> kBuildSpeedShift]; }
// The rules word with that build speed (a percent; any other value -> Original 100).
constexpr std::uint32_t withBuildSpeed(std::uint32_t rules, int percent) {
    std::uint32_t i = 0;
    for (std::uint32_t k = 0; k < 4; ++k)
        if (kBuildSpeeds[k] == percent) i = k;
    return (rules & ~kBuildSpeedMask) | (i << kBuildSpeedShift);
}
// "Multiplayer-only units: Off" (DaveKing12345, GitHub #88; World::noMpOnlyUnits): skirmish / multiplayer sidebars
// leave out the templates the original only gives outside the campaign (Thumper, Grenadier, Stealth Raider, MP Sardaukar).
inline constexpr std::uint32_t kNoMpOnlyUnits = 1u << 28;
// "Idle harvesters: Back to work" (MrChaser and strategyfun, YouTube co-op stream 2026-12-14; World::idleHarvesters).
inline constexpr std::uint32_t kIdleHarvesters = 1u << 29;
// "Start positions: Shared" (Pirate667, Discord #suggestions; SkirmishSetup::sharedStarts): several armies may begin on
// one start position (lobby picks may repeat; every army without a pick begins on one random start).
inline constexpr std::uint32_t kSharedStarts = 1u << 30;
// "Fog of war: On" (Mihail, Discord; snowgoos and strategyfun, YouTube co-op stream; game/fog.hpp, docs/fog-of-war.md).
// Presentation and picking only (the simulation never reads it), but the host sets it for every player. The lobby's
// default: on in versus, off in co-op.
inline constexpr std::uint32_t kFogOfWar = 1u << 31;
// Every bit this build knows (bits 0..31). A rules word from elsewhere (a remembered lobby in settings.ini, written
// by another build) keeps only these: a bit this build does not know is dropped (knownRules).
inline constexpr std::uint32_t kKnownRulesMask = 0xFFFFFFFFu;
constexpr std::uint32_t knownRules(std::uint32_t rules) { return rules & kKnownRulesMask; }
// (Cheats have no bit: always off in multiplayer - cheat orders are dropped.)
}  // namespace mp_rules

// The second rules word (not original; MpStart::rules2, net::LobbySettings::rules2): every bit of the first one is in
// use. Each rule has its own save tail. Repair Pad airlift reaches the World via setMpRules, Push infantry via GameStart.
namespace mp_rules2 {
// "Building placement: Push infantry" (disorderforever-cmd, GitHub #90; World::pushInfantry).
inline constexpr std::uint32_t kPushInfantry = 1u << 0;
inline constexpr std::uint32_t kRepairAirlift = 1u << 1;
inline constexpr std::uint32_t kSmarterHarvesters = 1u << 2;
inline constexpr std::uint32_t kImperialGuard = 1u << 3;
// Bit 4 was "Wall placement: Line" in test build 4 of 0.0.8: not used again in 0.0.8.
// "Construction: On site" (the owner; World::onSite).
inline constexpr std::uint32_t kOnSite = 1u << 5;
// Drop bits this build does not know from a remembered lobby or a message.
inline constexpr std::uint32_t kKnownRules2Mask = kPushInfantry | kRepairAirlift | kSmarterHarvesters | kImperialGuard | kOnSite;
constexpr std::uint32_t knownRules2(std::uint32_t rules) { return rules & kKnownRules2Mask; }
}  // namespace mp_rules2

// The houses a skirmish / multiplayer player (human or computer) may play: the original's three, plus the Emperor
// (house 3, not original; docs/play-as.md "The Emperor in skirmish"): the Harkonnen tree with the Imperial yard and
// heavy factory, the Imperial palace and the Sardaukar (as the co-op "Own base" partner; docs/multiplayer.md section 11).
inline constexpr int kSkirmishEmperor = 3;
inline bool skirmishHouseValid(int h) { return h >= 0 && h <= kSkirmishEmperor; }

// Skirmish (GameType 1) parameters normally set by the lobby. The local player is side 0;
// computer players take sides 1..aiPlayers (Setup_SpawnMapObjects 0x469790 skirmish pass).
struct SkirmishSetup {
    const formats::TechPos* techPos = nullptr;  // bin/TECHPOS.BIN (null: MCVs only)
    int playerHouse = 0;              // gMisHouseId[MySideID] (0 Atreides, 1 Harkonnen, 2 Ordos; 3 the Emperor, not original)
    int aiPlayers = 1;                // gNetAIPlayers
    int techLevel = 7;                // gNetTechLevel
    std::uint32_t startingCredits = 5000;  // gNetStartingCredits (the AIs get 7000/10500/14000)
    int unitCount = 10;               // gNetUnitCount: TECHPOS entries used per player (<= 10)
    int worms = 1;                    // gNetWorms
    int difficulty = 1;               // gDifficultyLevel
    // Additions (defaults keep the old behaviour): srand seed of the game (the original seeds
    // with time()), the player's colour (gNetPlayerColor, 0..7) and the crates option.
    std::uint32_t seed = 1;
    int playerColor = 0;
    bool crates = false;              // gNetCrates: NumberOfCrates (VARS) random crates on the map
    // Several human players (docs/multiplayer.md). Empty = the original local skirmish: one human
    // on side 0 with playerHouse / playerColor. Otherwise the humans take sides 0..n-1 (as the
    // original's network game: NetPlayerCount humans first), the computer players the sides after
    // them, and the world runs as a multiplayer game (World::multiplayer(): every human side gets
    // gNetStartingCredits, its own shroud plane and speech, and no computer player).
    struct Human {
        int house = 0;   // 0 Atreides, 1 Harkonnen, 2 Ordos, 3 the Emperor (not original)
        int color = 0;   // 0..7 (bin/COLOURS); unique per player
        int team = 0;    // 0 = no team; equal non-zero teams are allied (diplomacy 0)
        int spawn = -1;  // start location index (map order), -1 = the original's choice
        std::uint32_t customRgb = 0;  // free colour 0x00RRGGBB (docs/multiplayer.md "Free colours"); 0 = the preset `color`;
                                      // `color` is then the nearest preset (what the 0..7 consumers see)
    };
    std::vector<Human> humans;
    std::vector<int> aiTeams;  // team of each computer player (missing = 0, no team)
    // Per computer player (not original; the team skirmish lobbies), missing or -1 = the original's choice:
    // the house (else drawn by the RNG, which is still drawn so the rest of the game start is unchanged), the
    // colour 0..7 (else drawn), and the AI difficulty 0..2 (else `difficulty`).
    std::vector<int> aiHouses, aiColors, aiDifficulties;
    // The local player's team in a single-human skirmish (`humans` empty; with `humans` their own `team` counts).
    // With any non-zero team the lobby teams set the diplomacy (applyTeams) as in multiplayer.
    int playerTeam = 0;
    // Multiplayer lobby rules (mp_rules bits; only with `humans`): they replace the frontend's
    // own settings (Rules::unlimitedObjects, Modern movement, rally points, order limit...).
    std::uint32_t mpRules = 0, mpRules2 = 0;
    // Co-op skirmish (several humans share side 0 against the computer players; game::skirmishSetupOf): the lobby's
    // "Enemy strength" (mp_rules::enemyStrengthOf(mpRules)) scales the computer players at the start
    // (World::coopScaleEnemies). False = versus / single player: no scaling.
    bool coopSkirmish = false;
    // "Start positions: Shared" (not original; Pirate667, Discord #suggestions, ROADMAP 0.0.7; also
    // mp_rules::kSharedStarts in `mpRules`): a start picked in the lobby may hold several armies, and every army
    // without a pick begins on ONE random start (a brawl from the first second). False = the original: one army per
    // start, the others as far apart as possible. A setup rule: it only changes the spawn (spawn.cpp).
    bool sharedStarts = false;
    // Explicit locations use the row-major order of the map flags. The local
    // player is separate from humans so a solo match stays single-player.
    int playerSpawn = -1;
    std::vector<int> aiSpawns, aiCredits;  // -1 / missing = automatic or the difficulty's starting funds
    // "Ready bases" (not original; docs/map-generator.md, game/start_kit.hpp; the owner 2026-12-18): 0 none (the MCV), 1 Outpost,
    // 2 Base, 3 Full base. Every start (human and computer) gets the kit laid out from its start position instead of the MCV;
    // the starting units still arrive. A setup rule: it only changes the spawn (save meta + protocol when the lobby field lands).
    int readyBases = 0;
    bool imperialGuard = false;  // Solo skirmish. In network matches the host's second rules word wins.
    bool savedImperialOpponent = false;  // only while resuming a local save without individual AI houses
    bool hasEmperor() const {
        if (playerHouse == kSkirmishEmperor || savedImperialOpponent) return true;
        for (const auto& h : humans) if (h.house == kSkirmishEmperor) return true;
        for (int h : aiHouses) if (h == kSkirmishEmperor) return true;
        return false;
    }
};

// Derived only in skirmishes with an Imperial player. Art and simulation must agree on indexes even with a
// custom Templates.bin. The simulation owns its copy and never depends on which art pack the player mounted.
struct ImperialRoster {
    const formats::Templates* base = nullptr;
    formats::Templates data;
    int soldier = -1, drop = -1, guard = -1;
};
std::shared_ptr<ImperialRoster> makeImperialRoster(const formats::Templates& base, bool withGuard);

// --- Cheats (cheats.cpp; not original). Per-side build availability override of one
// building/unit template: Default = the original rules (prerequisites, tech level, house).
enum class BuildOverride : std::uint8_t { Default = 0, Allowed = 1, Blocked = 2 };
// Cheat reinforcement (not original) waiting for its time: at `due` (gGameTicks) it becomes
// ordinary carryall Delivery records (the .MIS Reinforcement event path, startReinforcement).
struct ScheduledReinforcement {
    int id = 0;
    int side = 0;
    std::uint32_t due = 0;          // game tick
    std::uint32_t ordered = 0;      // game tick the order was executed
    int x = -1, y = -1;             // drop tile; -1 = near the side's base (when it is due)
    int edge = -1;                  // Delivery::entryEdge
    std::vector<std::uint8_t> units;  // unit types (any number; 25 per carryall)
};

struct CheatState {
    std::array<std::array<std::uint8_t, formats::kMaxBuildingTypes>, kMaxSides> buildingOverride{};  // BuildOverride
    std::array<std::array<std::uint8_t, formats::kMaxUnitTypes>, kMaxSides> unitOverride{};
    // Free deliveries not yet handed to a carryall/frigate (unit types; at most 39 per trip,
    // queued whenever one of the side's 10 delivery slots is free).
    std::array<std::vector<std::uint8_t>, kMaxSides> deliveryBacklog{};
    std::array<std::uint8_t, kMaxSides> instantBuild{};  // production finishes in one tick (still paid)
    bool used = false;                                   // any cheat order was executed
    std::vector<ScheduledReinforcement> reinforcements;  // pending, in order of execution
    int nextReinforcementId = 1;
};

// Factory rally point (not original): units leaving the factory (and starport deliveries to
// it) get a move order to (x, y). `timeAdded` identifies the building (slots are reused).
struct RallyPoint {
    int side = 0, building = kNoIndex;
    std::uint32_t timeAdded = 0;
    int x = 0, y = 0;
};
// A unit on its way out of a factory with a rally point: moved there once it has left.
struct RallyPending {
    int side = 0, unit = kNoIndex;
    std::uint32_t since = 0;
    int x = 0, y = 0;
};

// Attack-move (not original; attack_move.cpp): an armed ground unit on its way to (destX, destY)
// that engages enemies it meets. phase 0 = moving to the destination, 1 = engaged (chasing /
// firing) since it stood on (leashX, leashY). `type` guards against a reused slot.
struct AttackMove {
    int side = 0, unit = kNoIndex, type = 0;
    int destX = 0, destY = 0;
    int phase = 0;
    int leashX = 0, leashY = 0;
};

// Shift-queued order (not original; order_queue.cpp): one step of a unit's order list, run when the unit
// has finished what it was doing. The steps of one unit keep their order in World::orderQueue_ (the
// first entry of a unit is its next step). `type` guards against a reused slot; `kind` is a
// World::Order::Kind (Move, AttackUnit, AttackBuilding, AttackTile, AttackMove, Guard, DockRefinery,
// RepairUnit, Deploy).
struct QueuedOrder {
    int side = 0, unit = kNoIndex, type = 0;
    int kind = 0;
    int x = 0, y = 0;
    int targetSide = 0, targetIndex = kNoIndex;
};

// Modern skirmishes only. A request temporarily assigns one small squad,
// one production preference, or a one-off gift under the room transfer rule.
enum class AllyCommand : std::int32_t {
    None, Defend, GuardBase, Attack, Escort, Follow, Retreat, AntiAir, Tanks, Units, Credits, Cancel
};
enum class AllyReply { Ok, Unavailable, TransfersOff, CoolingDown, LowFunds, LowForces, NoHarvester, NoEscort, Busy };
struct AllyPlan {
    static constexpr std::uint32_t kDuty = 1800, kTraining = 3000, kAid = 1500;
    AllyCommand task = AllyCommand::None;
    std::int32_t by = -1, x = 0, y = 0, group = -1, leader = kNoIndex;
    std::uint32_t since = 0;
    AllyCommand training = AllyCommand::None;
    std::int32_t trainFor = -1, remaining = 0;
    std::uint32_t trainSince = 0;
    std::uint32_t lastAid = 0;
    bool aidSent = false, recalled = false;
    bool operator==(const AllyPlan&) const = default;
    void stopTraining() {
        training = AllyCommand::None;
        trainFor = -1;
        remaining = 0;
        trainSince = 0;
    }
};

// "AI: Modern" (not original; ai_modern.cpp, re/notes/ai.md "Modern AI"): the attack army of one computer side.
// Its units sit in one CAI group (`group`, task 0, skipped by MonitorGroups). Phases: 0 none (no target), 1 gather
// in rows at the home rally point, 2 march in legs (rally -> staging point outside the target's turret range, where
// the rows re-form -> target base), 3 assault (attack-move on the target's buildings). Pure integers; saved in the
// rules tail (v15) only when the rule is on.
struct ModernAiArmy {
    std::int32_t phase = 0;                   // 0 idle, 1 gather at home, 2 march to the stage, 4 hold there, 5 march to the target, 3 assault
    std::int32_t group = -1;                  // CAI group of the army (-1 = none yet)
    std::int32_t targetSide = -1;
    std::int32_t targetX = 0, targetY = 0;    // target base centre (tile)
    std::int32_t stageX = 0, stageY = 0;      // staging point (tile) outside the target's defences: the wave re-forms here
    std::int32_t rallyX = 0, rallyY = 0;      // home rally point (tile): the wave gathers here first
    std::int32_t leg = 0, legs = 0;           // march waypoint index / count (phase 2)
    std::int32_t legsToStage = 0;             // legs from the rally point to the staging point (the rest: to the target)
    std::uint32_t phaseTick = 0;              // gameTicks when the phase began
    std::uint32_t legTick = 0;                // gameTicks when the current leg began
    std::int32_t peak = 0;                    // largest assembled count in this gather
    std::uint32_t peakTick = 0;               // when the peak last grew
    std::int32_t launched = 0;                // members when the wave left the staging point
    std::int32_t arrived = 0;                 // members within 10 tiles of the army centre when the assault began
    std::int32_t waves = 0;                   // waves launched so far
    std::uint8_t ignoreHarvesters = 0;        // this wave walks past harvesters (game RNG at launch)
    std::int32_t wpX = 0, wpY = 0;            // (v16) current march waypoint (tile), phases 2 / 5
    std::uint32_t stageTick = 0;              // (v16) when the staging point last moved (threat avoidance cool-down)
    // (0.0.7; save version: kModernAi007Version) flank attacks, growing / committed waves, home defence, allied
    // waves, harvester raids, "AI: Scale to player" (re/notes/ai.md §8).
    std::int32_t fallbacks = 0;               // waves in a row that fell back (the next grows, then commits)
    std::uint8_t committed = 0;               // this wave turns back only after losing 70 % (and outweighed)
    std::uint8_t flanks = 0;                  // 0 = one group; 2 / 3 = flank groups (flank 0 = `group`, the rest `flank`)
    std::uint8_t flankDone = 0;               // bit per flank: at the end of its march (phase 2: its staging point)
    std::uint8_t stageReady = 0;              // phase 4: this wave is ready to attack (allied waves wait for each other)
    std::uint8_t scaleToPlayer = 0;           // "AI: Scale to player" (GitHub #90): wave size / pace from the enemy's
    std::int32_t ready = 0;                   // phase 1: members on their rally slots (allied waves add theirs up)
    std::uint32_t launchTick = 0;             // when the current wave launched (allies launch with their leader)
    std::int32_t resumePhase = 0;             // home defence (phase 6): the phase to go back to (1 or a regroup)
    std::uint32_t defendTick = 0;             // home defence: when attackers were last seen at the base
    std::int32_t raidGroup = -1;              // Hard: harvester raid (CAI group), -1 = none
    std::uint32_t raidTick = 0;               // when the last raid began
    std::int32_t flankWaves = 0;              // statistics: waves that split into flanks
    std::int32_t defences = 0;                // statistics: times the army turned back to defend the base
    struct Flank {                            // flank 1 / 2 (flank 0 uses group / stageX / wpX / legTick above)
        std::int32_t group = -1;              // CAI group
        std::int32_t stageX = 0, stageY = 0;  // its staging point
        std::int32_t wpX = 0, wpY = 0;        // its march waypoint
        std::uint32_t legTick = 0;
    };
    std::array<Flank, 2> flank{};
};

// What a smart order (World::smartOrder) did.
//   Friendly: the target is an own/allied object and no Ctrl - the original selects it instead
//             (the frontend decides; Modern controls move there).
//   Enter: an own refinery with only harvesters selected, or an own repair pad with a vehicle selected: the dock /
//          repair-pad order was issued (World::orderEnterBuilding). Only without Ctrl and Alt; Modern controls' right click.
//   TurretAttackUnit / TurretAttackBuilding: no units selected, the selected own barrel
//             building(s) were ordered to fire (GenerateBuildingAttack{Unit,Building}Order).
enum class SmartOrder { None, Move, AttackUnit, AttackBuilding, AttackTile, Friendly, TurretAttackUnit, TurretAttackBuilding,
                        Enter };

class World {
public:
    // Mission start, campaign path (Game_Init 0x448550 steps 1-3: CreateSide for all sides,
    // .MIS globals, LoadMapData + TILEATR, Setup_SpawnMapObjects 0x469790).
    // `scriptSide` (not original, "Play as any side", docs/play-as.md): the side the mission was
    // written for (Missions/<map>.ini SideId) when the human plays another side `mySide`; -1 or
    // == mySide = a normal start. The chosen side loses its computer player, the mission's side
    // gets one (its .MIS AI block), and the outcome follows the play-as rules (mission.cpp).
    // `difficultyLevel` = gDifficultyLevel, set before Game_Init as the DIFFICULTY page does: ActivateAI
    // reads it (Hard: UnitBuildRate x1.5), so it must be known before the computer players start.
    // `yourHouse` (not original, "Your house", docs/play-as.md): 0..2 = the human side plays that house
    // instead of the mission's (a side that already has it takes the human side's house; house-only map
    // objects and event units of the changed sides become their new house's); -1 = the mission's houses.
    World(const formats::MapFile& map, const formats::MisFile& mission, const formats::TileAtr& tileAtr,
          const formats::TileData& tileData, Rules rules, int mySide = 0, int scriptSide = -1,
          int difficultyLevel = 1, int yourHouse = -1);
    // Skirmish start on a multiplayer map with _SPAWN.MIS: AI sides, random AI houses, an MCV
    // and TECHPOS starting units per player at the map's spawn locations; default win/lose rules.
    World(const formats::MapFile& map, const formats::MisFile& mission, const formats::TileAtr& tileAtr,
          const formats::TileData& tileData, Rules rules, const SkirmishSetup& setup);
    // Empty map (all cell flags 0, tile 0) for tests and tools; diplomacy: all enemies.
    World(int width, int height, Rules rules, int mySide = 0);

    // One model tick: gGameTicks++, pending orders, ModelUpdate 0x458e90.
    void tick();

    int width() const { return width_; }
    int height() const { return height_; }
    // Large maps (game/coord_rules.hpp): how coordinate narrowings behave on this map; derived from the size.
    CoordRules coords() const { return CoordRules{coordModeFor(width_, height_)}; }
    // The original's flat y*width+x index (x = -1 / width still reach the row before / after, as there). An index
    // outside the map array (only from corrupt data: a crafted mission, save or rules file) reaches a scratch cell
    // instead of memory past the array: it reads as an empty cell and absorbs writes.
    Cell& cell(int x, int y) {
        const std::size_t i = static_cast<std::size_t>(y) * width_ + x;
        if (i >= cells_.size()) [[unlikely]] return outsideCell();
        return cells_[i];
    }
    const Cell& cell(int x, int y) const {
        const std::size_t i = static_cast<std::size_t>(y) * width_ + x;
        if (i >= cells_.size()) [[unlikely]] return outsideCell();
        return cells_[i];
    }
    static Cell& outsideCell() {
        static thread_local Cell scratch;
        scratch = Cell{};
        return scratch;
    }
    bool inBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

    std::array<Side, kMaxSides>& sides() { return sides_; }
    const std::array<Side, kMaxSides>& sides() const { return sides_; }
    Unit* unit(int side, int index);        // GetUnit: live unit in that slot, or null
    Building* building(int side, int index);

    std::uint32_t gameTicks() const { return gameTicks_; }
    Random& rng() { return rng_; }
    const Rules& rules() const { return rules_; }
    // The Sardaukar drop's template index (-1: none in this game) and the unit whose sidebar icon it shows.
    int sardaukarDropType() const { return sardaukarDropType_; }
    int sardaukarIconType() const { return sardaukarIconType_; }
    int imperialGuardType() const { return ownTemplates_ ? ownTemplates_->guard : -1; }
    // The skirmish / multiplayer Emperor's perks (Sardaukar drop, Guild favour, Imperial tribute): house 3 in a skirmish.
    bool imperialPerks(int side) const { return skirmish && side >= 0 && side < kMaxSides && sides_[side].house == kSkirmishEmperor; }
    std::uint32_t starportDelay(int side) const;  // starportFrigateDelay ("Guild favour": shorter for the skirmish Emperor)
    // The building group of the Imperial palace when this game has the Emperor's perks (-1: none).
    int imperialPalaceGroup() const {
        return sardaukarDropType_ >= 0 ? rules_.templates->bin.units[sardaukarDropType_].prereq1BuildingGroup : -1;
    }
    // "Unit limit" (not original): false = the original 1000 shared slots per side; chosen when
    // the game starts (Rules::unlimitedObjects) and saved with it.
    bool unlimitedObjects() const { return unlimitedObjects_; }
    // "Order limit" (not original; a UI setting, not saved): how many selected units one group
    // order reaches - kOrderUnitsOriginal like the original's Generate*Order, 0 = all of them.
    int orderUnitLimit() const { return orderUnitLimit_; }
    // (Multiplayer: fixed by the lobby rule kRuleUnlimitedOrders; the call is ignored.)
    void setOrderUnitLimit(int n) {
        if (!mp_.active) orderUnitLimit_ = n < 0 ? 0 : n;
    }
    // The units a group order of `side` reaches (Generate*Order 0x459450..0x459c40): the selected
    // units that are not dead (state 0x11), in the side's list order, passing `filter`, at most
    // orderUnitLimit() of them. The original stops collecting at 0x40 - the rest get no order.
    template <class F> std::vector<int> orderGroup(int side, F&& filter) const {
        std::vector<int> out;
        if (side < 0 || side >= kMaxSides) return out;
        const Side& s = sides_[side];
        for (int i = s.firstUnit; i != -1; i = s.nextObject(i)) {
            if (orderUnitLimit_ > 0 && static_cast<int>(out.size()) >= orderUnitLimit_) break;
            const Unit& u = s.units[static_cast<std::size_t>(i)];
            if (u.selected && u.state != UnitState::Dead && filter(u)) out.push_back(i);
        }
        return out;
    }
    std::vector<int> orderGroup(int side) const {
        return orderGroup(side, [](const Unit&) { return true; });
    }
    // MySideID: the PRIMARY human side - single player: the player; multiplayer: the lowest human
    // side. Its shroud lives in Cell::shroud and the original's single-player rules that name
    // "the player" use it. It is model state (saved, the same on every peer), never "the local
    // viewer": a session keeps its own local side (setViewSide / Session::playerSide_).
    int mySide() const { return mySide_; }

    // ===================================================================================
    // Several human sides (not original in this form; docs/multiplayer.md).
    // ===================================================================================
    // A side played by a person: no computer player, its own shroud plane, its own speech
    // (SoundEvent::side). Single player: exactly mySide(). Multiplayer: the start's human set.
    bool isHuman(int side) const {
        return mp_.active ? ((mp_.humans >> (side & 7)) & 1) != 0 : side == mySide_;
    }
    std::uint8_t humanMask() const { return mp_.active ? mp_.humans : static_cast<std::uint8_t>(1u << (mySide_ & 7)); }
    bool multiplayer() const { return mp_.active; }
    // Makes this a multiplayer world with these human sides (bit per side): their computer
    // players are switched off, each side but mySide() gets a shroud plane. mySide() stays when
    // it is in `mask` (else the lowest human side). The multiplayer skirmish constructor calls
    // it before the spawn; co-op "take an ally" calls it on a constructed campaign world with
    // `revealNow` (the new plane is revealed around that side's objects) - the mission's
    // scripts still treat scriptSide() as the player, and win / lose is shared by every human.
    void setHumanSides(std::uint8_t mask, bool revealNow = false);
    // The lobby rules of a multiplayer game (mp_rules bits; docs/multiplayer.md "Lobby rules"):
    // stored in the world (saved, hashed), so no peer's own settings can reach the simulation.
    // They set Modern movement, rally points and the order limit, and processOrder drops orders
    // the rules do not allow (cheats always; extended queue / attack-move / rally points when off).
    // Every tick re-applies them (a frontend writing rallyPointsEnabled cannot change them).
    void setMpRules(std::uint32_t rules, std::uint32_t rules2 = 0);
    std::uint32_t mpRules() const { return mp_.rules; }
    // Phase C stamped events (net/net_session.hpp control records; every peer calls them at the same
    // point of the same tick, before that tick's orders). Not saved as such: what they change is.
    // surrender: skirmish - the side's units and buildings are destroyed and it counts as lost; a co-op
    // mission - the shared mission is lost. aiTakeover: a human side nobody plays any more gets a
    // computer player (skirmish sides are activated then; a campaign ally keeps its mission AI block).
    void surrender(int side);
    void aiTakeover(int side);
    // Co-op "own base" (game/coop.hpp; docs/multiplayer.md "Co-op modes"), on a constructed campaign world
    // before setHumanSides: player 2's free side gets the house, colour, diplomacy (allied with the player and
    // the player's allies, enemy of the player's enemies), tech level and credits of the player's side, an MCV
    // and a small TECHPOS escort at the spawn, and becomes the co-op partner: the mission's Base Destroyed /
    // Units Destroyed conditions on the player's side count the partner's buildings and units too (shared win
    // and lose: neither loses the mission alone while the other stands).
    void coopAddPartner(const CoopPartnerSetup& p);
    // Two bases against the mission's computer players ("Own base"): every computer side hostile to a human side gets
    // credits x1.5, its unit build rate and emergency build rate intervals x2/3 and its attack strength x1.25
    // (capped at 100 %).
    // "Enemy strength" (not original; mp_rules::enemyStrengthOf, owner 2026-12-09): `level` Normal / Co-op / Hard co-op,
    // `ownBase` = the co-op "Own base" mode. Normal: only Own base is scaled (the values above, as before the rule);
    // Co-op: Own base keeps those values, the one-base modes (Shared base, Play the ally, co-op skirmish) get credits
    // x1.25, the build rate intervals x3/4 and attack strength +15 %; Hard co-op (every mode): credits x1.75, the
    // intervals x1/2, attack strength +30 %. Co-op and Hard co-op also copy the hostile sides' starting units
    // (coopCopyStartingUnits) and scale their scripted waves (coopScaledWave). No RNG; called once at the start.
    void coopScaleEnemies(int level, bool ownBase, unsigned fixedCreditSides = 0);
    // The extra starting units of `level` (Co-op: one copy of every second unit of each type per side, so a type's N
    // units become ceil(1.5 N); Hard co-op: one copy of each), for every non-human side hostile to a human side, in
    // the fixed order sides 0..7, each side's unit update order; each copy on the nearest free cell around its
    // original (World::nearestFreeTile, radius 4, never on an object), with its facing and guard state. Not copied:
    // aircraft, sandworms, MCVs and harvesters. Consumes no RNG. Returns the number of units added.
    int coopCopyStartingUnits(int level);
    // A co-op mission's scripted wave (.MIS Reinforcement / Starport Delivery / Unit Spawn) for `side`: the list with
    // the extra units of the lobby's Enemy strength appended (Co-op 1.5x, Hard co-op 2x, rounded up per type) when
    // `side` is a computer side hostile to the humans; otherwise the list unchanged.
    std::vector<std::uint8_t> coopScaledWave(int side, const std::uint8_t* units, int count) const;
    // The Enemy strength in effect for the running game's scripted waves: a co-op mission's lobby rule, else Normal.
    int coopWaveLevel() const { return mp_.active && !skirmish ? mp_rules::enemyStrengthOf(mp_.rules) : mp_rules::kEnemyNormal; }
    int coopPartner() const { return mp_.active ? static_cast<int>(static_cast<std::int8_t>(mp_.coopPartner)) : -1; }
    // Transfers to allies (not original; game/transfer.cpp; lobby rule "Transfers to allies", mp_rules::transfersOf;
    // strategyfun and MrChaser, YouTube co-op stream; the owner). Only in a multiplayer game, only from a human side to
    // another human side allied both ways (diplomacy 0) that is still in the game; never to an enemy or a computer side.
    // Queued orders (GiveUnits / SendCredits), so every peer runs them in the same tick; processOrder refuses what the
    // rule does not allow. Units: ground units only (no aircraft, no MCV, no sandworm), alive and free: not carried, in
    // the air, deviated, inside a building, on a repair pad or deploying. A soldier changes sides together with every
    // other soldier of its side in its cells (cells hold one side's infantry), else it stays. The units keep their
    // health, spice load and place, stop what they did (a short move to their own cell) and lose their selection.
    // Credits: taken from the sender's cash first, then its spice; paid to the receiver as cash; refused when the
    // sender has less than the amount.
    bool transferTargetOk(int side, int toSide) const;  // the sides, the alliance and the game (not the rule)
    bool canGiveUnits(int side, int toSide) const { return transferTargetOk(side, toSide) && mp_rules::transfersOf(mp_.rules) >= mp_rules::kTransfersUnits; }
    bool canSendCredits(int side, int toSide) const { return transferTargetOk(side, toSide) && mp_rules::transfersOf(mp_.rules) == mp_rules::kTransfersAll; }
    bool unitTransferable(int side, int index) const;  // one unit's own conditions (not the infantry cell rule)
    int transferableCredits(int side) const;           // what SendCredits may take: cash + spice with the pending drips
    // Queues the order for the transferable units among `units` (max 255); returns how many went into it (0: nothing queued).
    int orderGiveUnits(int side, int toSide, const std::vector<int>& units);
    bool orderSendCredits(int side, int toSide, int amount);
    // What the last tick transferred (render-only output, not saved): the receiving player's notice.
    struct TransferEvent {
        int fromSide = 0, toSide = 0, units = 0, credits = 0;
    };
    const std::vector<TransferEvent>& transferEvents() const { return transfers_; }
    // The outcome for one side: single player = gameEndState() for mySide(); multiplayer = that
    // side's own result (defeated / last one standing with its allies).
    GameEnd gameEndState(int side) const;
    // `side`'s shroud byte of a cell (as Cell::shroud): mySide() reads Cell::shroud, other human
    // sides their plane; a side without a plane sees everything shrouded (0x11).
    std::uint8_t shroudOf(int side, int x, int y) const;
    // The sight circle of radius r (0..7, CIRCLES.BIN): 0 = inside (the fog of war's sight, game/fog.hpp).
    std::uint8_t sightCircle(int r, int row, int col) const { return circleMask(r, row, col); }
    // The viewer (presentation only, not saved, never read by rules that change the model):
    // the renderers' "us" (cloaked units, soft shroud). -1 = mySide().
    void setViewSide(int side) { viewSide_ = side; }
    int viewSide() const { return viewSide_ >= 0 ? viewSide_ : mySide_; }
    // Swaps viewSide()'s shroud plane into Cell::shroud so the renderers (which read
    // Cell::shroud) draw that side's view; call again to swap back (render-time only, like
    // render/motion.cpp: a tick must never run while swapped). No-op for mySide().
    void swapViewShroud();

    std::uint8_t diplomacy(int observer, int other) const { return diplomacy_[observer & 7][other & 7]; }
    void setDiplomacy(int observer, int other, std::uint8_t v) { diplomacy_[observer & 7][other & 7] = v; }

    // Player orders, queued and executed at the start of the next tick (ProcessOrder 0x457810).
    void orderMove(int side, int unitIndex, int tileX, int tileY);  // order 0x13
    void orderStop(int side, int unitIndex);                        // ExecStopOrder 0x4576b0
    // ProcessOrder cases 0x14/0x15/0x16 for one unit (the Generate*Order filters are applied
    // by smartOrder; these check what ProcessOrder itself checks).
    void orderAttackUnit(int side, int unitIndex, int targetSide, int targetIndex);
    void orderAttackBuilding(int side, int unitIndex, int targetSide, int targetIndex);
    void orderAttackTile(int side, int unitIndex, int tileX, int tileY);
    // ProcessOrder cases 0xb / 0xc (orders 0x1e / 0x1f) for one building: an own building with a
    // barrel (template barrelArt != -1, not dying) goes to state 4 / 5 against the target.
    void orderBuildingAttackUnit(int side, int buildingIndex, int targetSide, int targetIndex);
    void orderBuildingAttackBuilding(int side, int buildingIndex, int targetSide, int targetIndex);
    // The order part of the battlefield click handler 0x4433a0 (mode 0, left button released; the
    // selection / deploy / dock / repair-pad cases stay in the frontend). Targets as the original:
    //   unit under the cursor (cloaked enemies count as none): own/allied without Ctrl -> Friendly;
    //     units selected -> GenerateUnitAttackUnitOrder 0x4596f0, except Alt (`forceMove`) on
    //     non-own infantry with a crusher selected and a drivable cell -> GenerateUnitMoveOrder to
    //     the cell (crushers run the infantry over, nobody attacks); no units but a selected barrel
    //     building that can reach the mouse tile (CanBuildingAttackTile 0x497140) ->
    //     GenerateBuildingAttackUnitOrder 0x459d20;
    //   building: own/allied without Ctrl -> Friendly; a selected barrel building (checked first)
    //     in range (IsBuildingInRange_0 0x497530) -> GenerateBuildingAttackBuildingOrder 0x459de0;
    //     units -> GenerateUnitAttackBuildingOrder 0x459800 (own building: only with an armed unit);
    //   nothing: Ctrl (`forceAttack`) -> GenerateUnitAttackTileOrder 0x4598d0 (units only - the
    //     original has no building attack-tile order); else GenerateUnitMoveOrder.
    // Uses the selected units of `side` in list order (max 64) with the original per-order
    // filters; flickers the target and records the unit response (PlayUnitResponse 0x49f240) for
    // unit orders. None = nothing ordered (the original then selects the object, if any).
    SmartOrder smartOrder(int side, int pixelX, int pixelY, bool forceAttack = false, bool forceMove = false);
    // GetSelectedBuildingWithBarrel 0x4a5860: the first selected own building with a barrel.
    const Building* selectedBarrelBuilding(int side) const;
    std::size_t pendingOrders() const { return orders_.size(); }  // queued for the next tick
    void discardPendingOrders() { orders_.clear(); }              // debug / input checks only (never in a real game)

    // ===================================================================================
    // Cheats (cheats.cpp, not original). Queued like every other order and executed at the
    // start of the next tick, so they are deterministic and survive save/load. Executing any
    // of them sets cheatsUsed(). They consume RNG only where a reused original mechanism does
    // (concrete tiles of a spawned building, the units' own AI ...).
    // ===================================================================================
    bool orderCheatSetCredits(int side, std::int32_t credits);   // credits() becomes exactly this
    bool orderCheatAddCredits(int side, std::int32_t delta);     // immediately (no drip)
    bool orderCheatTechLevel(int side, int level);               // 1..9 (9: construction yards too)
    bool orderCheatBuildingOverride(int side, int type, BuildOverride mode);
    bool orderCheatUnitOverride(int side, int type, BuildOverride mode);
    bool orderCheatResetOverrides(int side);
    // Free delivery of `count` units of `type`: by starport frigate when the side has a primary
    // starport (no stock/price/6-unit limits, several trips when needed), otherwise by carryall
    // to a free tile near the base. Credits are not touched.
    bool orderCheatDeliver(int side, int type, int count);
    bool orderCheatRevealMap(int side = -1);                      // RevealMap for `side` (-1: mySide())
    bool orderCheatInstantBuild(int side, bool on);
    // Spawn objects for ANY side through ModelAddUnit / ModelAddBuilding. Units: each on the
    // nearest free tile around (tileX, tileY). Buildings: footprint top-left at (tileX, tileY);
    // must be on the map and free (canCheatSpawnBuilding), adjacency/terrain rules ignored.
    bool orderCheatSpawnUnit(int side, int type, int tileX, int tileY, int count = 1);
    bool orderCheatSpawnBuilding(int side, int type, int tileX, int tileY, bool concrete = false);
    bool canCheatSpawnBuilding(int type, int tileX, int tileY, std::array<bool, 16>* tileOk = nullptr) const;
    BuildOverride buildingOverride(int side, int type) const;
    BuildOverride unitOverride(int side, int type) const;
    bool instantBuild(int side) const { return side >= 0 && side < kMaxSides && cheats_.instantBuild[side] != 0; }
    bool cheatsUsed() const { return cheats_.used; }
    int cheatDeliveriesPending(int side) const;  // units still in the backlog
    // Reinforcement by carryall (the .MIS Reinforcement event mechanism) after `delayTicks`
    // game ticks (0 = at once): `units` (unit types) dropped at tile (x, y) - x < 0: a free tile
    // near the side's base when it is due - by carryalls entering from `edge` (0 N, 1 E, 2 S,
    // 3 W; -1 the nearest edge). 25 units per carryall, up to the side's 10 delivery slots.
    bool orderCheatReinforce(int side, const std::vector<std::uint8_t>& units, std::uint32_t delayTicks, int x = -1,
                             int y = -1, int edge = -1);
    bool orderCheatCancelReinforcement(int id);
    const std::vector<ScheduledReinforcement>& cheatReinforcements() const { return cheats_.reinforcements; }

    // ===================================================================================
    // Factory rally points (not original; rally.cpp). Orders like the others; the points are
    // saved. rallyPointsEnabled (the "Factory rally points" setting, saved with the game) off:
    // points are kept but not used.
    // ===================================================================================
    bool rallyPointsEnabled = true;
    bool canHaveRallyPoint(int side, int buildingIndex) const;  // own factory, Starport or Repair Pad
    bool orderSetRallyPoint(int side, int buildingIndex, int tileX, int tileY);
    bool orderClearRallyPoint(int side, int buildingIndex);
    bool rallyPoint(int side, int buildingIndex, int& tileX, int& tileY) const;

    // ===================================================================================
    // Attack-move (not original; attack_move.cpp). Queued like a move order (the frontend sends
    // it to the orderGroup units): an armed ground unit walks to the tile; on its way it engages
    // the enemies that come into weapon range (the original's FindNearestEnemy /
    // FindNearestEnemyBuilding searches), chases them at most kAttackMoveLeash tiles, then goes
    // on; at the tile it guards (state 3). Unarmed units and aircraft get a plain move order.
    // Any other order to the unit ends it. Saved (World::attackMoves_).
    // ===================================================================================
    static constexpr int kAttackMoveLeash = 8;  // tiles from where the engagement began
    void orderAttackMove(int side, int unitIndex, int tileX, int tileY);
    // Sends the selected units of `side` (orderGroup: the order limit) on an attack-move to the
    // tile; returns how many got the order (0 = none selected / off the map).
    int orderGroupAttackMove(int side, int tileX, int tileY);
    const std::vector<AttackMove>& attackMoves() const { return attackMoves_; }
    bool isAttackMoving(int side, int unitIndex) const;

    // ===================================================================================
    // Shift-queued orders (not original; order_queue.cpp, docs/STATUS.md "Controls"). A unit keeps a list
    // of orders (at most kMaxQueuedOrders): Order::QueueOrder appends one step (the frontend turns the
    // unit orders of a Shift + right click into QueueOrder with queueOrdersSince); each tick a unit that is
    // idle or guarding (and not attack-moving) starts its next step. Any ordinary order to the unit clears
    // its list. Saved and hashed (a marked tail, only when a list exists: unused = the same bytes).
    // ===================================================================================
    static constexpr int kMaxQueuedOrders = 32;
    static bool queueableOrder(int kind);  // the unit order kinds a list may hold
    // Turns the queueable unit orders queued since pendingOrderCount() was `from` into QueueOrder steps
    // (the frontend: Shift held while an order click runs). Returns how many were turned.
    int queueOrdersSince(std::size_t from);
    const std::vector<QueuedOrder>& queuedOrders() const { return orderQueue_; }
    int queuedOrderCount(int side, int unitIndex) const;

    // ===================================================================================
    // "Unit movement: Modern" (not original; modern_move.cpp, docs/modern-movement.md): ground
    // vehicles drive at any angle on string-pulled paths, accelerate / brake, turn while
    // driving, queue and spread out instead of reserving tiles; a group move order gives each
    // vehicle its own tile around the target. This rule leaves infantry, aircraft and worms alone.
    // Chosen when the game starts (before the first tick) and saved with it; Original
    // (false) is bit-exact with the original game.
    // ===================================================================================
    bool modernMovement() const { return modernMovement_; }
    void setModernMovement(bool on) { modernMovement_ = mp_.active ? (mp_.rules & mp_rules::kModernMovement) != 0 : on; }
    // Optional for infantry, independent of the vehicle movement rule. Chosen at game start.
    bool infantryTurns() const { return infantryTurns_; }
    // Per-game rule. The host's bit takes precedence over local settings.
    bool veterancy() const { return veterancy_; }
    void setVeterancy(bool on);
    std::uint64_t veteranStep(const Unit& u) const;
    int veteranRank(const Unit& u) const;
    veterancy::Bonuses veteranBonuses(const Unit& u) const {
        return u.experience && veterancy_ ? veterancy::bonuses(sides_[u.side].house, veteranRank(u)) : veterancy::Bonuses{};
    }
    void setInfantryTurns(bool on) { infantryTurns_ = mp_.active ? (mp_.rules & mp_rules::kInfantryTurns) != 0 : on; }
    // "Starport: retry blocked deliveries" (not original; economy.cpp, PR #44 by morfidon): a frigate keeps the
    // paid cargo and retries when the drop tile is blocked or the unit pool is full (the original gives up after
    // 0x51 tries and cancels the delivery). Off = the original rules, bit-exact. Saved in its own tail (v13).
    bool starportRetry() const { return starportRetry_; }
    void setStarportRetry(bool on) { starportRetry_ = mp_.active ? (mp_.rules & mp_rules::kStarportRetry) != 0 : on; }
    // "Build on the top row of the map" (not original; production.cpp / spawn.cpp, issue #28 by atesin): the
    // original refuses building placement and concrete on map row 0; the community patch (FunkyFr3sh,
    // buildable-top-row-of-map) removes that for the player's placement and ModelAddConcrete. The AI's own
    // placement search (canAIPlaceBuilding) and MCV deployment keep the row-0 refusal in the patch too.
    bool buildTopRow() const { return buildTopRow_; }
    void setBuildTopRow(bool on) { buildTopRow_ = mp_.active ? (mp_.rules & mp_rules::kBuildTopRow) != 0 : on; }
    // "Wall repair" (not original; production.cpp / economy.cpp; Wolfblade and TAK02, Discord 2026-12-07): the
    // original never repairs walls (the wall template lacks the repairable flag 0x200). With the rule on, repair
    // mode works on own walls at the normal building rate (Model_RepairBuildings: ((cost * BuildingRepairValue) >> 1)
    // / maxHP credits, min 1, per BuildingRepairValue HP), and a finished wall placed on an own damaged wall
    // restores it to full health (C&C style). Off = the original rules, bit-exact. Saved in the rules tail (v20).
    bool wallRepair() const { return wallRepair_; }
    void setWallRepair(bool on) { wallRepair_ = mp_.active ? (mp_.rules & mp_rules::kWallRepair) != 0 : on; }
    // "Starport order limit" (not original; economy.cpp / ai.cpp; Duke Falcon, forum.dune2k.com 2026-12-08): the
    // original refuses a starport pick once 6 units are picked in total (ModelStarportPick 0x456fd0). The rule
    // allows 10 / 15 / 20 or Unlimited (0), which stops at kStarportUnlimitedCap = 40: one frigate's cargo
    // (Delivery::units) and also every unit the 8 starport types can hold (5 each). 6 = the original rules,
    // bit-exact. Saved in the rules tail (v21) only when it is not 6.
    // "6 per starport" (kStarportPerStarport, 0.0.7, ROADMAP "starport limit per starport"): the cap is 6 x the
    // starports the side owns (at most 40); a purchase is split into frigate loads of 6, the first to the primary
    // starport and the next ones to the side's other starports, each with its own frigate (economy.cpp).
    static constexpr int kStarportUnlimitedCap = 40;
    static constexpr int kStarportPerStarport = mp_rules::kStarportPerStarport;
    int starportOrderLimit() const { return starportOrderLimit_; }
    bool starportPerStarport() const { return starportOrderLimit_ == kStarportPerStarport; }
    int starportOrderCap(int side) const;  // economy.cpp
    int starportCount(int side) const;     // the side's starports (economy.cpp)
    void setStarportOrderLimit(int limit) { starportOrderLimit_ = mp_.active ? mp_rules::starportLimitOf(mp_.rules) : validStarportLimit(limit); }
    static constexpr int validStarportLimit(int v) { return v == 10 || v == 15 || v == 20 || v == 0 || v == kStarportPerStarport ? v : 6; }
    // "Build speed" (not original; DaveKing12345, GitHub #86, ROADMAP 0.0.7): Original (100) / 150 / 200 / 300 percent
    // of the original production speed for buildings, upgrades and units of every side (ruleBuildStep scales the
    // per-tick progress step after the original's percent rules, production.cpp). 100 = bit-exact. Saved in the 0.0.7
    // rules tail when not 100.
    int buildSpeedPercent() const { return buildSpeedPercent_; }
    void setBuildSpeedPercent(int percent) {
        buildSpeedPercent_ = mp_rules::buildSpeedOf(mp_.active ? mp_.rules : mp_rules::withBuildSpeed(0, percent));
    }
    // "Multiplayer-only units" (not original option; DaveKing12345, GitHub #88, ROADMAP 0.0.7): On (Original) / Off.
    // The original lists the templates flagged multiplayerOnly (Thumper, Grenadier, Stealth Raider, MP Sardaukar)
    // outside the campaign (UpdateIcons 0x46c0b0). Off: skirmish / multiplayer sidebars leave them out too (also for
    // the computer players, who build from the same icons). Saved in the 0.0.7 rules tail when Off.
    bool noMpOnlyUnits() const { return noMpOnlyUnits_; }
    void setNoMpOnlyUnits(bool off);  // production.cpp (refreshes the sidebars)
    // "Idle harvesters" (not original; MrChaser and strategyfun, YouTube co-op stream 2026-12-14, ROADMAP 0.0.7):
    // Original / Back to work. The original leaves a harvester the player moved somewhere idle for ever. With the rule a
    // harvester of any side that stays idle for kIdleHarvesterTicks goes back to harvesting the nearest spice (as after a
    // delivery; economy.cpp updateIdleHarvesters). Original = bit-exact. Saved in the 0.0.7 rules tail when on.
    static constexpr std::uint32_t kIdleHarvesterTicks = 1200;  // one minute at the default game speed (20 ticks/s)
    static constexpr std::uint32_t kIdleHarvesterPeriod = 16;   // how often idle harvesters are looked at
    bool idleHarvesters() const { return idleHarvesters_; }
    void setIdleHarvesters(bool on) { idleHarvesters_ = mp_.active ? (mp_.rules & mp_rules::kIdleHarvesters) != 0 : on; }
    // "Building placement" (not original; disorderforever-cmd, GitHub #90, ROADMAP 0.0.7): Original / Push infantry.
    // The original refuses a building over any unit. With the rule a human side may place a building over its own
    // infantry (production.cpp): canPlaceBuilding accepts footprint cells that hold only its own infantry when every one
    // of those soldiers gets a free walkable cell within kPushRadius of the footprint (pushPlan; else refused as
    // before). Placing sends them there (Move orders) and leaves a pending placement: the building goes up on the first
    // tick the footprint is free (the build-up sound, as when placed at once); the soldiers that stand still on it are
    // sent again every kPushRecheckTicks; it is dropped (the building stays ready to place) after kPushTimeoutTicks,
    // when the spot can no longer be built on, or when the side places / cancels / loses the ready building. Computer
    // players and concrete keep the original rule. Off = bit-exact. The rule comes from the setup (multiplayer:
    // mp_rules2::kPushInfantry), not from MpState; saved with the pending placements in the PUSH world tail.
    struct PendingPlacement {
        std::int32_t type = -1;  // building type waiting to go up (-1 none)
        std::int32_t x = 0, y = 0;
        std::uint32_t since = 0;  // gameTicks when it was placed
    };
    struct PushMove {
        int unit = kNoIndex;  // slot of the soldier
        int x = 0, y = 0;     // the cell it walks to
    };
    static constexpr int kPushRadius = 3;
    static constexpr std::uint32_t kPushRecheckTicks = 16;
    static constexpr std::uint32_t kPushTimeoutTicks = 300;
    bool pushInfantry() const { return pushInfantry_; }
    void setPushInfantry(bool on) { pushInfantry_ = on; }

    // On leaving a refinery, choose reachable spice and spread out the fleet.
    bool smarterHarvesters() const { return smarterHarvesters_; }
    void setSmarterHarvesters(bool on) { if (!mp_.active) smarterHarvesters_ = on; }
    // "Construction: Original / On site" (not original; on_site.cpp, docs/on-site-construction.md; the owner, after X3M,
    // TAK02, TheVekToR, CTLN7, Nanakio and Module, Discord). A building is placed first and then built on its place, over the
    // original's whole building time (yards, power, difficulty, "Build speed"), paid little by little. Any number of sites
    // can be placed; the yard builds them in that order. Implies "Concrete: Not needed". Every side. Off = bit-exact. Fixed
    // for the running game. Multiplayer: mp_rules2::kOnSite. Saved in the SITE world tail.
    struct Site {
        std::int32_t type = -1;
        std::int32_t x = 0, y = 0;     // top-left of the footprint
        std::int32_t building = kNoIndex;  // the slot once its foundation stands (at most one per side)
        std::int32_t line = 0;         // the walls dragged in one go share a number; 0 = placed alone
        std::uint32_t waited = 0;      // ticks its turn has waited for free ground
        ProductionSlot slot{};         // progress and what was paid
    };
    enum class SiteState { Waiting, Blocked, Building, NoMoney, NoYard };
    static constexpr std::size_t kMaxSites = 1000;           // per side: the object pool of the original
    static constexpr std::uint32_t kSiteWaitTicks = 100;     // then the next one is built first
    bool onSite() const { return onSite_; }
    void setOnSite(bool on);
    const std::vector<Site>& sites(int side) const { return sites_[static_cast<std::size_t>(side & 7)]; }
    int siteAt(int side, int x, int y) const;                // index into sites(side), -1 = none
    int siteCount(int side, int type) const;
    const Site* siteOf(const Building& b) const;             // nullptr: not a site
    SiteState siteState(int side, int index) const;
    bool isWallType(int type) const;                         // a single-cell wall: dragged as a line
    // The cells a wall dragged from (x0, y0) to (x1, y1) marks: a straight line, the longer axis wins, cells that are not
    // free are left out.
    std::vector<std::pair<int, int>> wallCells(int side, int type, int x0, int y0, int x1, int y1) const;
    bool orderPlaceWalls(int side, int type, int x0, int y0, int x1, int y1);
    bool orderCancelSite(int side, int x, int y);            // the site on that cell (with the rest of its wall line)
    bool orderCancelSiteType(int side, int type);            // the last one placed of the type (the sidebar card)

    // Optional pickup after a vehicle clears the Repair Pad, off in every preset.
    bool repairAirlift() const { return repairAirlift_; }
    void setRepairAirlift(bool on) { if (!mp_.active) repairAirlift_ = on; }
    const PendingPlacement& pendingPlacement(int side) const { return pendingPlacement_[static_cast<std::size_t>(side & 7)]; }
    // The soldiers of `side` on the footprint of `type` at x, y and a cell for each (in slot list order, each to the
    // nearest free cell, ties in ring / row-major order). False when the rule does not apply to the side / type or a
    // soldier has nowhere to go. No soldier there: true, no moves.
    bool pushPlan(int side, int type, int x, int y, std::vector<PushMove>* moves) const;
    // "Last enemy units" (not original; mission.cpp evaluateExists; strategyfun and MrChaser, YouTube co-op stream, and the owner, 2026-12-09): Original / Ignore harvesters.
    // With the rule on, a computer side with no buildings left no longer "exists" through its unarmed ground
    // vehicles (primaryWeapon -1, not infantry, not the MCV): a hidden last harvester stops holding the mission
    // open. Human sides keep the original counting (a player with only a harvester left does not lose). Only
    // gUnitsExist changes; the skirmish flags (_persideflags_6B8258) stay as the original. Off = bit-exact.
    // Saved in the rules tail (v22, bit 32) only when it is on.
    bool ignoreLastHarvesters() const { return ignoreLastHarvesters_; }
    void setIgnoreLastHarvesters(bool on) { ignoreLastHarvesters_ = mp_.active ? (mp_.rules & mp_rules::kIgnoreLastHarvesters) != 0 : on; }
    // Whether a unit of `side` keeps that side alive (gUnitsExist) under the current rules; evaluateExists' test.
    // Also used by the frontend's "Show last enemies" (which counts harvesters regardless: countHarvesters).
    bool countsAsLastUnit(int side, const Unit& u, bool countHarvesters) const;
    // "Worms eat thumpers" (not original; X3M, Discord #general 2026-12-05: the worms go to a deployed thumper and stay
    // there but never eat it): Original / On. The original draws a worm to a thumpering thumper on sand
    // (Worm_FindNearestThumper 0x44d500) but eats only non-infantry, so the thumper is never eaten. With the rule on, a
    // worm that arrives on or next to a working thumper waits kWormThumperDelay ticks, then swallows it through the same
    // path as a vehicle (lost counters, explosions, WORMATTACK for the owner, meals++). Off = bit-exact. Saved in the rules
    // tail (v23, bit 64) only when it is on.
    static constexpr int kWormThumperDelay = 60;  // ticks the worm waits at the thumper (3 s at GameSpeed 75)
    static constexpr int kWormWaitMark = 0x1000;  // the waiting worm's rememberX / Y: mark + thumper index / side
    bool wormsEatThumpers() const { return wormsEatThumpers_; }
    void setWormsEatThumpers(bool on) { wormsEatThumpers_ = mp_.active ? (mp_.rules & mp_rules::kWormsEatThumpers) != 0 : on; }
    // "Concrete: Original / Not needed" (not original option; Slon, Discord, ROADMAP 0.0.7, completed by the owner
    // 2026-12-19; the code names keep the first label "Building decay: Off"). The original places a building off
    // concrete at reduced health (ModelAddBuilding 0x4563b0: hp/2 + hp/2 * onConcrete / total) and slowly decays it
    // (building flag kDecays: -1 HP every 16 ticks down to half health, UpdateBuilding 0x49b7f0, buildings.cpp).
    // Not needed: every building starts at full health, nothing decays, concrete slabs leave the build lists (every
    // side, the AI too) and no concrete is laid automatically (start / mission buildings, the refinery's free
    // placement, ready bases). Concrete painted into the map stays. Original = bit-exact. Saved in the Slon rules tail.
    // The setter refreshes the build lists; for the map objects of a new game set Rules::concreteNotNeeded.
    bool noBuildingDecay() const { return noBuildingDecay_; }
    bool concreteNotNeeded() const { return noBuildingDecay_ || onSite_; }
    void setNoBuildingDecay(bool off);  // production.cpp (refreshes the sidebars)
    // "Firing on the move" (not original; Slon, Discord, ROADMAP 0.0.7): Original / On. The original fires in the attack
    // states (AttackUnit 0x496b00, AttackBuilding 0x496d10) only from a tile centre (posSteps == 0), so a chasing
    // vehicle first drives to the next centre. On: a vehicle whose weapon uses the turret (primaryWeaponUseBarrel, not
    // a fixed barrel; never infantry) also fires between tile centres when the target is in range, and drives on as the
    // original does (the turret aims on its own). Original = bit-exact. Saved in the Slon rules tail.
    bool fireOnTheMove() const { return fireOnTheMove_; }
    void setFireOnTheMove(bool on) { fireOnTheMove_ = mp_.active ? (mp_.rules & mp_rules::kFireOnTheMove) != 0 : on; }
    bool canFireOnTheMove(const Unit& u) const;  // the rule is on and this unit qualifies (combat.cpp)
    void aimOnTheMove(Unit& u);  // "Firing on the move" between tile centres (combat.cpp)
    // "Free harvester when none left" (not original; Module and TAK02, Discord #suggestions 2026-12-09): Original / On.
    // The original gives a free harvester only with a new refinery (ModelAddBuilding 0x4563b0) and some missions
    // script a replacement. With the rule on, every side (human or computer) that still owns a refinery but has no
    // harvester, none in a delivery on its way, gets one by carryall to its first refinery's dock (as a new
    // refinery's) kFreeHarvesterDelay ticks after it was first seen without one. A side whose mission script has its
    // own harvester replacement event is left to the script. Subsumes coopHarvesterReplacement. Off = bit-exact.
    // Saved in the rules tail (v24, bit 128, then freeHarvesterSince_) only when it is on.
    static constexpr std::uint32_t kFreeHarvesterDelay = 400;  // ticks (about 20 s at GameSpeed 75)
    bool freeHarvester() const { return freeHarvester_; }
    void setFreeHarvester(bool on) { freeHarvester_ = mp_.active ? (mp_.rules & mp_rules::kFreeHarvester) != 0 : on; }
    // Whether repair mode may start on this building: the template's repairable flag, or an own wall with the rule.
    bool repairable(const Building& b) const;
    // The own wall on a tile a finished wall may be placed on to restore it ("Wall repair"; kNoIndex = none).
    int damagedWallAt(int side, int tileX, int tileY) const;
    // "AI: Modern" (not original; ai_modern.cpp, re/notes/ai.md "Modern AI"): the computer players gather their attack
    // units at a staging point outside the target's defences, in rows (infantry in front, siege at the back), wait for
    // a wave size per difficulty, then attack together with attack-move; survivors regroup. Base building, economy
    // and defence stay the original AI. Off = the original AI, bit-exact. Saved in the rules tail (v14).
    bool modernAi() const { return modernAi_; }
    // A single-player Play as commander can use the army controller even
    // when the global AI setting leaves the other mission sides alone.
    bool playAsCommander(int side) const { return playAsCommander_ && side == scriptSide_ && !mp_.active; }
    bool modernAiFor(int side) const { return modernAi_ || playAsCommander(side); }
    // Maps above 255 (docs/large-maps.md): the Modern AI always plays them.
    void setModernAi(bool on) { modernAi_ = coords().large() || (mp_.active ? (mp_.rules & mp_rules::kModernAi) != 0 : on); }
    const ModernAiArmy& modernArmy(int side) const { return modernArmies_[side & 7]; }
    int modernArmySize(int side) const;  // living units in the side's army group (all its flanks)
    bool canAskAlly(int side, int ally) const;
    AllyReply allyReply(int side, int ally, AllyCommand task) const;
    bool orderAlly(int side, int ally, AllyCommand task, int tileX, int tileY);
    const AllyPlan& allyPlan(int ally) const { return allyPlans_[ally & 7]; }
    bool modernArmyOwnsGroup(int side, int group) const;  // a CAI group of the side's army (main, flank or raid)
    // "AI: Scale to player" (not original, GitHub #90; needs "AI: Modern"): the waves follow the enemy's strength
    // (armed units, buildings and money) instead of a fixed size per difficulty. Saved with the armies; off in
    // multiplayer (no lobby rule yet).
    bool modernAiScaling() const { return modernArmies_[0].scaleToPlayer != 0; }
    void setModernAiScaling(bool on) {
        for (ModernAiArmy& a : modernArmies_) a.scaleToPlayer = (on && !mp_.active) ? 1 : 0;
    }
    static int modernWaveSize(int difficulty);  // Easy 15, Normal 30, Hard 50
    int modernWaveWant(int side) const;  // the size the side's next wave waits for (scaling, fallbacks; ai_modern.cpp)
    bool isModernVehicle(const Unit& u) const;  // a unit the modern mover drives (Modern only)
    // The body heading in 65536ths of a turn (0 = north, clockwise): the modern heading, else
    // the 32-step facing. The modern heading only follows the facing while the modern mover
    // runs; a standing unit turned by something else (FireAt turning a turretless trike /
    // quad / missile tank towards its target, a carryall drop, ...) has a facing the heading
    // no longer rounds to - then the facing is the truth (the mover re-syncs on its next step).
    int unitHeading(const Unit& u) const {
        if (u.mm.heading >= 0 && isModernVehicle(u) && (((u.mm.heading + 1024) >> 11) & 31) == (u.facing & 31))
            return u.mm.heading;
        return (u.facing & 31) << 11;
    }

    // Object lookup with the original tile semantics (pixel inputs for units).
    const Unit* unitAt(int pixelX, int pixelY, int& sideOut, int& indexOut) const;  // GetUnitOnTile 0x4a5270
    const Building* buildingAt(int tileX, int tileY, int& sideOut, int& indexOut) const;  // GetBuildingOnTile_0 0x4a5640
    // Not original (UI helper, no simulation state): the selected own ground unit a click at (pixelX, pixelY) means -
    // the one the cell hit test (GetUnitOnTile) finds, else the selected one whose centre is nearest to the point
    // within `radius` px on both axes. A sprite is bigger than its cell and a moving unit holds one cell (two in the
    // original mover mid-step), so a click on the body of a driving MCV often lands on the next cell; the original
    // click then became a move order there (X3M, Discord 2026-12-05: "if you try to redeploy, it moves to another
    // location"). Returns the unit index or -1.
    int selectedUnitNear(int side, int pixelX, int pixelY, int radius) const;
    // "Show last enemies" (not original; UI helper, no simulation state; last_enemies.cpp): the ground units (flyers
    // and worms left out, harvesters included) of every computer side hostile to `viewer` that has no buildings
    // (walls do not count) and at most `maxUnits` such units left. Human sides are never listed.
    struct LastEnemyUnit {
        int side = 0, index = 0;
        float x = 0, y = 0;  // world pixels (the unit's simulated position)
    };
    std::vector<LastEnemyUnit> lastEnemyUnits(int viewer, int maxUnits = 5) const;
    // Read-only queries for the UI (mouse cursor choice, render/cursor.cpp).
    const Unit* unitAt(int pixelX, int pixelY, int& sideOut, int& indexOut, bool skipCloaked) const {
        return getUnitOnTile(pixelX, pixelY, sideOut, indexOut, skipCloaked);
    }
    bool buildingCanAttackTile(const Building& b, int x, int y) const { return canBuildingAttackTile(b, x, y, false); }
    bool buildingInRangeOf(const Building& b, const Building& target) const {  // IsBuildingInRange_0 0x497530
        int ox = 0, oy = 0;
        return isBuildingInRange(b, target, ox, oy);
    }

    // Per-tick outputs for the frontend.
    const std::vector<SoundEvent>& soundEvents() const { return sounds_; }
    // Bullets created during the last kShotEventTicks ticks (ShotEvent; render only).
    const std::vector<ShotEvent>& shotEvents() const { return shots_; }
    const std::array<BattleEvents, kMaxSides>& battleEvents() const { return battleEvents_; }
    const std::vector<WormMeal>& wormMeals() const { return wormMeals_; }
    // _ScreenShakes: set to 10 by DestroyBuilding, counted down by the model every tick
    // (FUN_00446690, which draws a random offset: see screenShakeOffset()).
    int screenShakes() const { return screenShakes_; }
    void clearScreenShakes() { screenShakes_ = 0; }  // not original: changes the RNG sequence
    // PlayUnitResponse(kind): unit type whose voice would play (-1 none) and 0 select / 1 order.
    int unitResponseType() const { return unitResponseType_; }
    int unitResponseKind() const { return unitResponseKind_; }
    // The original decrements Unit/Building::flicker once per drawn frame; call once per frame.
    void decayFlicker();
    int difficulty = 1;  // gDifficultyLevel (0 easy, 1 normal, 2 hard): cost % for survivors
    // Per-side computer-player difficulty (not original; the offline team skirmish lets each computer player
    // have its own): the level a side's AI uses (skirmish starting credits, ActivateAI's Hard bonus, AI: Modern
    // wave sizes, the Easy delivery skip). -1 (the default) = `difficulty`, so every original setup is unchanged.
    int sideDifficulty(int side) const {
        const int d = sideDifficulty_[static_cast<std::size_t>(side & 7)];
        return d < 0 ? difficulty : d;
    }
    void setSideDifficulty(int side, int level) {
        sideDifficulty_[static_cast<std::size_t>(side & 7)] = static_cast<std::int8_t>(level < 0 ? -1 : std::min(level, 2));
    }
    bool hasSideDifficulties() const {
        for (std::int8_t d : sideDifficulty_)
            if (d >= 0) return true;
        return false;
    }

    // Model functions (also used by tests). Return the object index or -1.
    int addUnit(int side, int type, int x, int y, int targetX, int targetY, int pxOffX = 0, int pxOffY = 0);
    int addBuilding(int side, int type, int x, int y, bool placeConcrete, bool noFreeHarvester = false,
                    bool noConyardAnim = false, bool site = false);
    // Ready bases (start_kit.cpp): the kit of `level` for `side` around its start; true when a construction yard was placed.
    bool placeStartKit(int side, int startX, int startY, int level, int techLevel);
    int myVersionOfBuildingFor(int group, int house) const {
        if (!rules_.templates || group < 0 || group >= formats::kMaxBuildingTypes || house < 0 || house >= 8) return -1;
        return rules_.templates->buildingHouseVersion[group][house];
    }
    void addConcrete(int side, int type, int x, int y, std::uint32_t mask4x4);

    // Movement queries (movement.cpp).
    bool canUnitUseSquare(int x, int y, const Unit& u, int side, int mode) const;  // 0x45d990
    std::int32_t getSpeed(const Unit& u) const;                                    // 0x49f3b0
    std::int32_t stepSpeed(const Unit& u) const;  // MoveUnit's damage/prone speed rule
    bool moveUnit(Unit& u);                                                        // 0x494260
    bool unitAdjustState(Unit& u, UnitState s);                                    // 0x49deb0

    const formats::UnitTemplate& unitTemplate(const Unit& u) const { return rules_.templates->bin.units[u.type]; }
    const formats::BuildingTemplate& buildingTemplate(const Building& b) const {
        return rules_.templates->bin.buildings[b.type];
    }

    // Combat model functions (combat.cpp / projectiles.cpp), public for tests and tools.
    // ModelAddBullet 0x456a30: returns the bullet index or -1.
    int addBullet(int side, int weapon, int delay, int firer, int srcX, int srcY, int dstX, int dstY,
                  int homingIndex = kNoIndex, int homingSide = -1);
    // ModelAddExplosion 0x456df0: returns the explosion index or -1.
    int addExplosion(int side, int type, int x, int y, std::int32_t z, std::uint32_t flags = 0, int delay = 0,
                     std::int32_t driftX = 0, std::int32_t driftY = 0);
    // DamageTiles 0x49d2e0 (pixel position, height 16.16, weapon, attacker side/index).
    void damageTiles(int px, int py, std::int32_t z, int weapon, int side, int firer, bool deviate,
                     int damageBonus = -1);
    void destroyUnit(Unit& u);                           // DestroyUnit 0x49cde0
    void destroyBuilding(Building& b, bool noSurvivors); // DestroyBuilding 0x49ca10

    // ===================================================================================
    // Economy / production API for the UI (production.cpp). Queries are immediate; every
    // mutation is an order queued like orderMove and executed at the start of the next tick
    // (ProcessOrder). The order functions apply the same filters the original UI applies
    // before generating the order (sidebar icon present, placement valid, ...) and return
    // false when the order was not queued.
    // ===================================================================================
    SideEconomy economy(int side) const;
    std::int32_t credits(int side) const;     // CashReal + SpiceReal
    bool radarActive(int side) const;         // an outpost and power >= 100 % (sidebar/minimap)
    // Sidebar contents right now (CSide icon lists, in sidebar order).
    std::vector<BuildOption> buildableBuildings(int side) const;
    std::vector<BuildOption> buildableUnits(int side) const;
    std::vector<BuildOption> upgradableBuildings(int side) const;  // CanSideUpgradeBuildingGroup
    // Optional rule for new games. A missing target means the primary
    // building. The UI sends a concrete index when a producer is selected.
    bool factoryQueues() const { return factoryQueues_; }
    void setFactoryQueues(bool on);
    bool productionBuilding(int side, int index) const;
    bool canProduceAt(int side, int type, int factory) const;
    int primaryProducer(int side, int type) const;
    int selectedProducer(int side, int type) const;  // UI only, never read by the simulation
    const std::vector<FactoryQueue>& factoryLines(int side) const { return factoryLines_[side & 7]; }
    // Shared queues have slots 0..9. Independent queues carry a building index.
    QueueState buildingQueue(int side) const;
    std::vector<QueueState> unitQueues(int side) const;  // active slots only
    QueueState unitQueueFor(int side, int unitType, int factory = kNoIndex) const;
    QueueState upgradeQueue(int side) const;
    // Production orders. Pick starts production or resumes it when on hold; cancel puts a
    // running item on hold first and cancels it (refunding what was paid) the second time.
    bool orderBuildBuilding(int side, int type);           // 0x24
    bool orderCancelBuilding(int side, int type);          // 0x25
    // Extended queue. The original slot holds the current building, even
    // when ready. Its unpaid successors are listed in click order.
    bool orderQueueBuilding(int side, int type, int count = 1);
    bool orderUnqueueBuilding(int side, int type, bool allowHead = false);
    const std::vector<std::uint8_t>& pendingBuildings(int side) const { return construction_[side & 7]; }
    int buildingCountQueued(int side, int type) const;
    // The outlet a completed order would use, or its producer if every exit is blocked. Read-only.
    const Building* unitProducer(int side, int type) const;
    bool orderBuildUnit(int side, int type, int factory = kNoIndex);               // 0x27
    bool orderCancelUnit(int side, int type, int factory = kNoIndex);              // 0x28
    // Extended unit queue (NOT ORIGINAL, re/notes/economy.md §10; the AI never uses it).
    // orderAutoAdd: +n units of `type` (n >= 1; capped at kAutoMaxCount; no-op on an infinite type).
    // orderAutoInfinite: make `type` infinite, or, when it already is, cancel it entirely (refund
    // of the unit in production as the original cancel). orderAutoRemove: one fewer (infinite:
    // finish the current unit, then stop); reaching 0 cancels the unit in production (refund).
    // Special weapons (palace units) are rejected (they are auto-picked by the original rules).
    bool orderAutoAdd(int side, int type, int n = 1, int factory = kNoIndex);
    bool orderAutoInfinite(int side, int type, int factory = kNoIndex);
    bool orderAutoCycle(int side, int type, int factory = kNoIndex);
    bool orderAutoRemove(int side, int type, int factory = kNoIndex);
    bool orderAutoCancel(int side, int type, int factory = kNoIndex);
    AutoQueueState autoQueueFor(int side, int unitType, int factory = kNoIndex) const;
    // Not original (presentation; Slovnoslon, YouTube): true when nothing more of `unitType`'s factory kind is waiting -
    // no production slot of that factory group holds a unit and no extended-queue run of the group is left (an infinite
    // run never completes). Without the extended queue every unit completes its order.
    bool unitOrderComplete(int side, int unitType, int factory = kNoIndex) const;
    bool orderUpgrade(int side, int buildingGroup);        // 0x2d
    bool orderCancelUpgrade(int side, int buildingType);   // 0x2e (template being upgraded)
    // Place the finished building (top-left of its 4x4 footprint at tileX/tileY).
    bool orderPlaceBuilding(int side, int type, int tileX, int tileY);  // 0x26
    // Placement cursor rule (Display__DrawPlacementMarkers 0x4285c0 / concrete 0x4288d0).
    // `tileOk` (optional, 16 entries, row-major 4x4) gets the per-tile marker state.
    bool canPlaceBuilding(int side, int type, int tileX, int tileY, std::array<bool, 16>* tileOk = nullptr) const;
    bool orderSetPrimary(int side, int buildingIndex);     // 0x20
    bool orderPrimaryClick(int side, int tileX, int tileY);  // click on an already selected own building -> SetPrimary
    bool orderRepairBuilding(int side, int buildingIndex); // 0x22 toggles repairing
    // Input convenience. Issue ordinary individual orders, skipping objects
    // outside a repair box or already targeted by an incoming repair order.
    int orderRepairs(int side, RepairGroup group, const std::vector<int>& skip = {});
    bool orderSellBuilding(int side, int buildingIndex);   // 0x23
    bool orderDeploy(int side, int unitIndex);             // 0x2f (MCV deploy, also other deployers)
    bool canDeployMcv(int side, int unitIndex) const;      // CheckIfMCVCanBeDeployedOn 0x443250
    // Whether a deploy order does something for this unit (the click handler 0x4433a0 / deploy cursor rule):
    // MCV on a valid site, Devastator (self-destruct), thumper on sand, saboteur with +0x29 >= 0xa0.
    bool canDeploy(int side, int unitIndex) const;
    bool orderDockAtRefinery(int side, int unitIndex, int refineryIndex);  // 0x17 (harvesters)
    // Send a vehicle to a repair pad (order 0x21; kNoIndex = the nearest pad when it gets there).
    // Infantry and dead units are rejected (GenerateRepairSelectedUnitsOrder filter).
    bool orderRepairUnit(int side, int unitIndex, int repairPadIndex = kNoIndex);
    // The own-building branch of the click handler 0x4433a0 (mode 0, no Ctrl): all selected units are harvesters and the
    // building is a refinery -> GenerateDockWithRefineryOrder 0x459540; else a repair pad with any selected vehicle ->
    // GenerateRepairSelectedUnitsOrder 0x4595e0 (vehicles only, the pad's index). Both flicker the building and record
    // PlayUnitResponse(1). False (nothing queued) when neither applies.
    bool orderEnterBuilding(int side, int buildingIndex);
    // The repair-mode (click mode 2) click on a unit at a world pixel: an own non-infantry unit below full health while a
    // repair pad exists -> GenerateRepairSingleUnitOrder (order 0x21 with pad 0xffff = the nearest pad; a far unit then
    // asks a carryall for a lift), the unit flickers. Returns the unit's type (for its order voice) or -1.
    int orderRepairModeUnit(int side, int pixelX, int pixelY);
    // Launch a ready palace weapon (order 0x30): behaviour::kDeathHand at (tileX, tileY),
    // kSaboteur / kFremen (units at the palace), kOrnithopter: the air strike on (tileX, tileY)
    // (Ornithopter_LaunchStrike 0x49e770). False when no finished item of that behaviour is queued.
    bool orderSpecialWeapon(int side, int behaviour, int tileX = 0, int tileY = 0);
    // Starport (re/notes/starport.md). The 8 slots of the starport page with price/stock/picked
    // counts; `starportOpen`: a primary starport exists (the STARPORT button); `starportBusy`:
    // an order is on its way (no picks until the frigate has unloaded, CSide +0x262a5).
    std::vector<StarportOption> starportUnits(int side) const;
    bool starportOpen(int side) const;
    bool starportBusy(int side) const;
    int starportPickedTotal(int side) const;
    std::int32_t starportOrderValue(int side) const { return sides_[side & 7].starportSpent; }
    bool orderStarportPick(int side, int type);    // GenerateStarportPickOrder 0x45a200 (0x29): pays now
    bool orderStarportUnpick(int side, int type);  // GenerateStarportUnpickOrder 0x45a260 (0x2a): refunds
    bool orderStarportPurchase(int side);          // GenerateStarportPurchaseOrder 0x45a2b0 (0x2b): send the frigate
    bool orderStarportCancel(int side);            // GenerateStarportCancelOrder 0x45a310 (0x2c): refund all picks
    // Sidebar Guard / Retreat buttons (click handler 0x4433a0): orders for the selected units of
    // `side` (at most 64, in list order). False when nothing was queued.
    bool orderGuardSelected(int side);    // GenerateUnitGuardOrder 0x459980 (0x18): alive, armed
    bool orderRetreatSelected(int side);  // GenerateUnitRetreatOrder 0x459ab0 (0x1a -> ProcessOrder case 7)
    bool orderRecallHarvesters(int side);  // whole side, nearest working refinery for each vehicle
    bool orderRetreatArmed(int side);      // whole side, armed ground units only
    bool orderScatterSelected(int side);  // X key: GenerateUnitScatterOrder 0x459a20 (0x19), the selected live units (max 64)
    bool orderSetPrimarySelected(int side);  // P key: GenerateBuildingSetPrimaryOrder 0x459ea0 for the selected buildings (silent)
    // CSide__FindBestBasePosition 0x46e3f0: centre of the buildings within 10 tiles of the
    // construction yard (primary) / first building. False (and a fallback position) when the
    // side has no building.
    bool findBestBasePosition(int side, int& tileX, int& tileY) const;

    // Economy model functions (public for tests and tools).
    std::uint32_t unitCost(int type, int side) const;                       // w__GetUnitCost 0x442bb0
    std::uint32_t buildingCost(int type, int upgradeLevel, int side) const; // GetBuildingCost 0x442be0
    std::uint32_t unitBuildSpeedPercent(int type, int side) const;          // 0x442a00
    std::uint32_t buildingBuildSpeedPercent(int side) const;                // 0x442b10
    // A fresh job at current power and difficulty. Excludes waiting for credits,
    // a free exit or earlier orders. Zero means no production rate is available.
    int buildDurationTicks(int side, int type, bool building) const;
    bool spend(int side, std::int32_t amount);  // FUN_0046c720 (checks cash+spice incl. pending)
    void addCash(int side, std::int32_t amount) { sides_[side].cashDrip += amount; }  // CSide__AddCash 0x46c7b0
    void addSpice(int side, std::int32_t amount) { sides_[side].spiceDrip += amount; } // FUN_0046c790
    void updateIcons(int side);  // CSide__UpdateBuildingAndUnitIconsAndBaseBoundaries 0x46be50
    const formats::Vars& vars() const { return rules_.vars ? *rules_.vars : defaultVars_; }
    const RulesExt& rulesExt() const {
        static const RulesExt kDefaults{};
        return rules_.ext ? *rules_.ext : kDefaults;
    }

    // ===================================================================================
    // Shroud (shroud.cpp). Cell::shroud = mySide()'s shroud (multiplayer: the other human sides
    // have their own planes, shroudOf / swapViewShroud). Cell::shroud low nibble:
    // 0 clear, 1 fully shrouded, 2..15 edge piece; high nibble: 2x2 checker variant
    // ((y&1)*2 + (x&1)). The renderer draws DATA.R16 frame kShroudFirstFrame + Cell::shroud
    // (re/notes/shroud.md).
    // ===================================================================================
    static constexpr int kShroudFirstFrame = 38;
    bool shrouded(int x, int y) const { return (cell(x, y).shroud & 0xF) == 1; }
    void revealMap();                         // RevealMap 0x44c480 (mySide())
    void revealMap(int side);                 // ... of `side`'s shroud
    void shroudMap(int side);                 // every cell of `side`'s shroud back to 1
    void revealCircle(int x, int y, int radius);  // RevealCircle 0x44e3b0 (radius 0..7; mySide())
    void revealCircleOf(int side, int x, int y, int radius);
    // ===================================================================================
    // Mission events / outcome (mission.cpp).
    // ===================================================================================
    GameEnd gameEndState() const;             // gWin / gLose
    bool gameOver() const { return gameOver_; }  // _GameOver (skirmish rules)
    const std::vector<MissionMessage>& messages() const { return messages_; }  // queued, oldest first
    void clearMessages() { messages_.clear(); }
    std::int32_t missionTimer() const { return timerValue_; }  // _gTimerValue ticks, -1 = hidden
    // Community extended event system (mission_ext.cpp): active for extended .MIS files.
    bool extendedEvents() const { return ext_.active; }
    const ExtMission& extMission() const { return ext_; }
    std::int32_t extVariable(int i) const { return ext_.vars[static_cast<std::size_t>(i & 255)].value; }
    ExtUiRequests& extUiRequests() { return extUi_; }
    // "Play as any side" (not original; docs/play-as.md): true when the human plays a side other
    // than the one the mission was written for. scriptSide() = the side the mission's events treat
    // as "the player" (the Spice Harvested condition, extended "my side" filters); = mySide()
    // in a normal game.
    bool playAs() const { return scriptSide_ >= 0; }
    // "Your house" (not original; your_house.hpp): the sides whose house was changed at the start (bit per
    // side; 0 = the mission's own houses). The unit / building template a changed side gets for `type`
    // (vanilla and extended events, map objects); unchanged sides: `type`.
    std::uint8_t houseSwapped() const { return houseSwapped_; }
    int yourHouseUnit(int side, int type) const;
    int yourHouseBuilding(int side, int type) const;
    int scriptSide() const { return scriptSide_ >= 0 ? scriptSide_ : mySide_; }
    bool buildingsExist(int side) const { return buildingsExist_[side & 7] != 0; }  // gBuildingsExist
    bool unitsExist(int side) const { return unitsExist_[side & 7] != 0; }          // gUnitsExist
    // Skirmish/multiplayer rules (GameType 1 / network): default win/lose instead of .MIS events.
    bool skirmish = false;
    // Multiplayer start locations found in the map (special 0x17, at most 8, in row-major order).
    const std::vector<std::array<int, 2>>& spawnLocations() const { return spawnLocations_; }
    // Computer players (ai.cpp).
    const AiState& ai(int side) const { return ai_[side & 7]; }
    AiState& ai(int side) { return ai_[side & 7]; }
    // Screen shake (FUN_00446690, every tick): pixel offset -2..2 while shaking.
    int screenShakeOffset() const { return screenShakeOffset_; }
    // Crates and spice blooms (re/notes/crates.md). Only `active` records are on the map.
    const std::array<Crate, kMaxCrates>& crates() const { return crates_; }
    // Pixel particles (sandworm sand spray); `particleCount()` = active records (0x6d1920).
    const std::vector<Particle>& particles() const { return particles_; }
    int particleCount() const { return particleCount_; }
    // Skirmish player colours (NetPlayersColor, 6 slots; colour index 0..7, never 4 or 7 for
    // computer players). -1 outside skirmish.
    // A free colour is packed into the int (kCustomColourFlag | nearest preset << 24 | 0x00RRGGBB): playerColor()
    // then reports the nearest preset (so every 0..7 consumer keeps working) and customColour() the colour (-1: none).
    static constexpr int kCustomColourFlag = 1 << 28;
    static int packPlayerColour(int preset, std::uint32_t rgb) { return rgb ? kCustomColourFlag | (preset & 7) << 24 | int(rgb & 0xFFFFFF) : preset & 7; }
    int playerColor(int side) const {
        if (side < 0 || side >= 8) return -1;
        const int v = playerColors_[side];
        return v >= 0 && (v & kCustomColourFlag) ? (v >> 24) & 7 : v;
    }
    int customColour(int side) const {
        if (side < 0 || side >= 8) return -1;
        const int v = playerColors_[side];
        return v >= 0 && (v & kCustomColourFlag) ? v & 0xFFFFFF : -1;
    }
    // Public for tests/tools: PlaceCrate 0x44e8e0 and SpiceMound 0x44ef10.
    void placeCrate(int x, int y, std::uint32_t timer, int type, int image, int respawns);
    void spiceMound(int x, int y, int size);

    // One queued player order (ProcessOrder's input). Public for the multiplayer order stream
    // (game/lockstep.hpp): a peer takes the orders its UI queued (takeOrders), sends them, and
    // every peer injects the tick's orders of all players in the canonical order (injectOrders).
    struct Order {
        // Original order codes (ProcessOrder 0x457810, switch on code - 0x13) in comments.
        enum Kind {
            Move,             // 0x13
            Stop,             // 0x1c
            AttackUnit,       // 0x14
            AttackBuilding,   // 0x15
            AttackTile,       // 0x16
            DockRefinery,     // 0x17 GenerateDockWithRefineryOrder 0x459540
            SetPrimary,       // 0x20 GenerateBuildingSetPrimaryOrder 0x459ea0
            RepairBuilding,   // 0x22 GenerateBuildingRepairOrder 0x45a150
            SellBuilding,     // 0x23 GenerateBuildingSellOrder 0x45a1a0
            BuildingPick,     // 0x24 GenerateBuildBuildingPickOrder 0x459f30
            BuildingCancel,   // 0x25 GenerateBuildBuildingCancelOrder 0x459f80
            PlaceBuilding,    // 0x26 GenerateBuildPlaceBuildingOrder 0x459fd0
            UnitPick,         // 0x27 GenerateBuildUnitPickOrder 0x45a0b0
            UnitCancel,       // 0x28 GenerateBuildUnitCancelOrder 0x45a100
            UpgradePick,      // 0x2d GenerateUpgradePickOrder 0x45a350
            UpgradeCancel,    // 0x2e GenerateUpgradeCancelOrder 0x45a3a0
            Deploy,           // 0x2f GenerateUnitDeployOrder 0x45a3f0
            Guard,            // 0x18 (ProcessOrder case 5; AI and the sidebar Guard button)
            Retreat,          // 0x1a GenerateUnitRetreatOrder 0x459ab0 (ProcessOrder case 7)
            RepairUnit,       // 0x21 GenerateRepairSelectedUnitsOrder 0x4595e0 (ProcessOrder case 0xe)
            SpecialWeapon,    // 0x30 GenerateSpecialWeaponOrder 0x45a440 (ProcessOrder case 0x1d)
            StarportPick,     // 0x29 (ProcessOrder case 0x16, ModelStarportPick 0x456fd0)
            StarportUnpick,   // 0x2a (case 0x17, ModelStarportUnpick 0x4570d0)
            StarportPurchase, // 0x2b (case 0x18, ModelStarportPurchase 0x457140)
            StarportCancel,   // 0x2c (case 0x19, ModelStarportCancel 0x4572f0)
            Scatter,          // 0x19 GenerateUnitScatterOrder 0x459a20 (ExecScatterOrder 0x457580)
            // Extended unit queue (not original; production.cpp). x = type, y = count / mode.
            AutoAdd,          // y = units to add
            AutoInfinite,     // y = 0 toggle one type, 1 append a recurring turn
            AutoRemove,       // y = 0 remove one, 1 cancel the whole type
            // Cheats (not original; cheats.cpp). x/y/unitIndex/targetIndex carry the arguments.
            CheatSetCredits,  // x = credits
            CheatAddCredits,  // x = delta
            CheatTechLevel,   // x = level
            CheatBuildingOverride,  // x = type, y = BuildOverride
            CheatUnitOverride,      // x = type, y = BuildOverride
            CheatResetOverrides,
            CheatDeliver,     // x = type, y = count
            CheatRevealMap,
            CheatInstantBuild,  // x = on
            CheatSpawnUnit,     // x/y tile, targetIndex = type, unitIndex = count
            CheatSpawnBuilding, // x/y tile, targetIndex = type, unitIndex = concrete
            CheatReinforce,     // x/y tile (-1 base), unitIndex = edge, targetIndex = delay, payload = types
            CheatCancelReinforcement,  // x = id
            // Rally points (not original; rally.cpp; not cheats). unitIndex = building, x/y tile (x < 0: clear).
            SetRallyPoint,
            // Appended after the rally order so saved queues keep their values.
            BuildingAttackUnit,      // 0x1e GenerateBuildingAttackUnitOrder 0x459d20 (ProcessOrder case 0xb)
            BuildingAttackBuilding,  // 0x1f GenerateBuildingAttackBuildingOrder 0x459de0 (case 0xc)
            AttackMove,              // not original (attack_move.cpp); x/y = destination tile
            // Transfers to allies (not original; transfer.cpp; lobby rule mp_rules::transfersOf).
            GiveUnits,    // targetSide = the receiving side, payload = the unit indices (u16, little endian)
            SendCredits,  // targetSide = the receiving side, x = the amount
            // Extended queue. Append new codes so older orders retain their wire values.
            QueueBuilding,    // x = building type, y = count
            UnqueueBuilding,  // x = type, y = 1 also permits holding/cancelling the head if none are waiting
            // Side-wide commands expand at execution. Their wire size is independent of the unit limit.
            RecallHarvesters, RetreatArmed,
            // Shift-queued orders (not original; order_queue.cpp): appends a step to the unit's order list.
            // unitIndex / x / y / targetSide / targetIndex: the step's; payload[0] = the step's Order::Kind.
            QueueOrder,
            AskAlly,  // targetSide = computer ally, targetIndex = AllyCommand, x/y = map tile
            // "Construction: On site" (not original; on_site.cpp). PlaceBuilding places a site while the rule is on.
            CancelSite,  // x, y = a cell of the site; x = -1: the last one placed of type y
            PlaceWalls,  // x, y = the first cell, targetIndex = type, payload = the last cell (u16 x, u16 y)
        } kind;
        int side, unitIndex, x, y;
        int targetSide = 0, targetIndex = kNoIndex;
        std::vector<std::uint8_t> payload{};  // variable-size argument (CheatReinforce: unit types)
    };
    // The orders queued since the last tick (by the UI / scripts), removed from the world.
    std::vector<Order> takeOrders() {
        std::vector<Order> out = std::move(orders_);
        orders_.clear();
        return out;
    }
    // Queues orders for the next tick, after any already queued (in this order).
    void injectOrders(std::vector<Order> orders) {
        for (auto& o : orders) orders_.push_back(std::move(o));
    }
    std::size_t pendingOrderCount() const { return orders_.size(); }

private:
    friend struct WorldTestAccess;
    friend struct LargeMapTestAccess;  // tests/large_maps_test.cpp
    friend struct SaveAccess;  // savegame.cpp: every mutable member must be listed there

    void initSides(const formats::MisFile* mission);
    void initEconomy(bool mission);  // Game_Init: icons, InitCash, queues, starport lists
    void spawnMapObjects(const formats::MapFile& map, const formats::TileAtr& tileAtr,
                         const formats::TileData& tileData, const SkirmishSetup* skirmish = nullptr);
    void updateSpiceInRegion(int x0, int y0, int x1, int y1);
    void markBuildingTiles(int side, int type, int x, int y);
    void buildingConcreteCount(int type, int x, int y, int& total, int& onConcrete);
    std::uint32_t* linearCellFlags(int x, int y);  // original's unchecked y*width+x indexing

    void processOrder(const Order& o);
    bool dispatchBaseOrders(int side, Order::Kind kind, bool execute);
    void processBuildingAttackOrder(const Order& o);  // ProcessOrder cases 0xb / 0xc
    void modelUpdate();
    bool updateUnit(Unit& u);
    void updateIdle(Unit& u);
    void updateGuarding(Unit& u);
    void updateMovingAway(Unit& u);
    bool updateDead(Unit& u);
    void updateLeavingBuilding(Unit& u);
    void updateMovingToRepairPad(Unit& u);                 // UpdateUnit case 0x16 (state 24)
    void updateRepairing(Unit& u);                         // case 0x17 (state 25)
    void tryRepairAirlift(Unit& u);
    void assignPickup(Unit& u, int i);
    bool safeRepairAirlift(const Unit& v, int x, int y, int tx, int ty) const;
    void divertRepairAirlift(Unit& c, PickupEntry& e, const Unit& v);
    void updateLeavingRepairPad(Unit& u);                  // case 0x18 (state 26)
    void updateWormWandering(Unit& u);                     // UpdateUnit case 0x19 (state 27)
    void wormSwallow(Unit& worm, Unit& victim, int victimSide);  // the vehicle meal of state 27 (also "Worms eat thumpers")
    Unit* thumperNextToWorm(const Unit& worm, int& sideOut);     // "Worms eat thumpers": a working thumper on / next to the worm
    void updateWormEating(Unit& u);                        // case 0x1a (state 28)
    void updateWormSleeping(Unit& u);                      // case 0x1b (state 29)
    void updateSelfdestruct(Unit& u);                      // case 0x1d (state 31)
    void updateThumper(Unit& u);                           // case 0x1e (state 32)
    bool deathHandFlight(Unit& u);                         // FUN_00494cd0 (false = exploded)
    void launchDeathHand(int side, int tileX, int tileY);  // FUN_0049e860
    void launchSardaukarDrop(int side, int tileX, int tileY);  // not original: a carryall brings the squad to the tile
    void specialWeapon(int side, int beh, int tileX, int tileY);  // ProcessOrder case 0x1d
    bool findThumper(int fromX, int fromY, int& ox, int& oy);              // FUN_0044d500
    bool findVehicleOnSand(int fromX, int fromY, int& ox, int& oy) const;  // FUN_0044d630
    void wormDust(int px, int py);                         // FUN_0045d730
    void freeUnit(Side& side, Unit& u);
    void freeBuilding(Side& side, Building& b);
    // PlaySoundAt 0x46f540 (positional).
    void playSound(int id, int tileX, int tileY) { sounds_.push_back({id, nullptr, 0, tileX, tileY}); }
    // ... guarded like the worm / thumper effects: only while pixel (px, py) is inside the
    // battlefield view and the sample is not already playing.
    void playSoundIfVisible(int id, int px, int py) {
        SoundEvent e{id, nullptr, 0, px >> 5, py >> 5};
        e.onScreen = e.unique = true;
        e.spotX = px;
        e.spotY = py;
        sounds_.push_back(e);
    }
    void playNamed(const char* name, int variant, int tileX, int tileY) {
        sounds_.push_back({-1, name, variant, tileX, tileY});
    }
    // The same sounds for one side's viewer only (the original's `side == MySideID` guards around
    // PlaySoundAt): recorded for every human side, tagged SoundEvent::side.
    void playNamedFor(int side, const char* name, int variant, int tileX, int tileY) {
        if (!isHuman(side)) return;
        SoundEvent e{-1, name, variant, tileX, tileY};
        e.side = side;
        sounds_.push_back(e);
    }
    void playSoundFor(int side, int id, int tileX, int tileY) {
        if (!isHuman(side)) return;
        SoundEvent e{id, nullptr, 0, tileX, tileY};
        e.side = side;
        sounds_.push_back(e);
    }
    // QueueAudioToPlay 0x46f820 of a named sample (S_POWERUP, S_CHATMSG, ...): always the
    // local player's (callers check the side).
    void speech(const char* name, bool queue, int throttle = 0, int priority = 0) {
        SoundEvent e{-1, name};
        e.queue = queue;
        e.throttle = throttle;
        e.priority = priority;
        sounds_.push_back(e);
    }
    // ... for `side`'s viewer (the callers' MySideID checks): recorded for every human side.
    void speechFor(int side, const char* name, bool queue, int throttle = 0, int priority = 0) {
        if (!isHuman(side)) return;
        speech(name, queue, throttle, priority);
        sounds_.back().side = side;
    }

    // combat.cpp
    const formats::WeaponTemplate& weapon(int w) const { return rules_.templates->bin.weapons[w]; }
    int warheadVersus(int weapon, int armour) const;
    std::uint32_t warheadRadius(int weapon) const;
    int closestBuildingTileManhattan(const Building& b, int x, int y, int& ox, int& oy) const;  // 0x49d170
    void closestBuildingTile(int x, int y, const Building& b, int& ox, int& oy) const;          // 0x497390
    bool canUnitAttackTile(const Unit& u, int x, int y, bool air) const;                        // 0x497270
    bool canBuildingAttackTile(const Building& b, int x, int y, bool air) const;                // 0x497140
    bool isBuildingInRange(const Building& b, const Building& target, int& ox, int& oy) const;  // 0x497490
    bool findNearestEnemy(int px, int py, int side, std::uint32_t fixedRange, int& ox, int& oy, int& oSide,
                          int& oIndex, int primary, int secondary, bool includeCloaked, bool air,
                          bool worms, int rangeBonus = 0) const;                                                    // 0x4a4900
    bool findNearestEnemyBuilding(int px, int py, int side, int& ox, int& oy, int& oSide, int& oIndex,
                                  int primary, int secondary, bool turretsOnly, int rangeBonus = 0) const;         // 0x4a4fd0
    int newBestBullet(int primary, int secondary, std::uint32_t dist2, int targetSide, int targetIndex,
                      int targetKind, int rangeBonus = 0) const;                                                    // 0x49e9d0
    bool unitDecloak(Unit& u);                                                                  // 0x49f5c0
    bool unitCloak(Unit& u);                                                                    // 0x49f580
    bool enemyNearStealth(int x, int y, int side, int r) const;                                 // 0x49f750
    void updateStealth(Unit& u);                                                                // 0x49f610
    void fireAt(Unit& u, int tx, int ty, int targetSide, int targetIndex, int targetKind);     // 0x495b90
    bool attackUnit(Unit& u);                                                                   // 0x496b00
    bool attackBuilding(Unit& u);                                                               // 0x496d10
    bool attackTile(Unit& u);                                                                   // 0x496ff0
    bool unitTileOccupiedByBuilding(const Unit& u) const;                                       // 0x49d280
    void breakAlliance(int victimSide, int attackerSide);                                       // 0x49f870
    Unit* changeUnitOwner(int fromSide, int toSide, int index, bool keepState);                 // 0x46d2e0
    bool captureBuilding(int fromSide, int toSide, int index);                                  // 0x46d6d0
    void updateInfiltrating(Unit& u);                                                           // UpdateUnit case 0x15
    bool deviatedOwnerAlive(const Unit& u) const;                                               // FUN_0049fb40
    bool getRandomAdjacentTileExt(int& x, int& y);  // GetRandomAdjacentTile 0x4979a0
    void releaseSurvivors(Building& b);                                                         // 0x4977a0
    ArtSize buildingImageSize(const Building& b) const;
    ArtSize buildingFrameSize(int art, int frame) const;

    // buildings.cpp
    bool updateBuilding(Building& b);                                                           // 0x49b7f0
    void rotateBuildingTurret(Building& b, int want);                                           // 0x493fd0
    void buildingFireAt(Building& b, int tx, int ty, int targetSide, int targetIndex, int kind); // 0x496030
    bool buildingAutoTarget(Building& b);                                                       // 0x496790
    bool buildingAttackUnit(Building& b);                                                       // 0x4975d0
    bool buildingAttackBuilding(Building& b);                                                   // 0x4976b0
    void removeBuildingFromMap(Building& b);                                                    // 0x44dee0
    void placeBuildingSkirt(int x, int y, int type);                                            // 0x44f1b0
    void removeBuildingSkirt(int x, int y, int type);                                           // 0x44f2f0
    void reassignPrimary(Side& s, const Building& b);                                           // 0x46d9a0

    // projectiles.cpp
    std::size_t explosionCount() const;                       // explosion/animation types available
    const formats::ExplosionTemplate& explosionTemplate(int type) const;
    int animationFrames(int type) const;                      // gAnimationArtFrames 0x6d5fd0
    std::uint32_t animationFlags(int type) const;             // animationArtFlags 0x6e5750
    int projectileDirections(int weapon) const;               // gProjectileArtDirs 0x795340 [weapon]
    bool updateBullet(Bullet& b);                                                               // 0x49be60
    bool updateExplosion(Explosion& e);                                                         // 0x49dd80
    bool moveUnitSimple(Unit& u, bool releaseFrom, bool markTo);                                // 0x495560

    // modern_move.cpp (Modern movement)
    bool moveUnitModern(Unit& u);
    bool modernStaticPass(int x, int y, const Unit& u) const;
    int modernUnitCellCost(int x, int y, const Unit& u) const;  // not original: A* cost of a unit's cell
    bool modernAttackApproach(const Unit& u, int ex, int ey, int& ax, int& ay, bool direct = false) const;  // not original: group attack fan
    bool modernGuardCanReach(const Unit& u, int epx, int epy) const;  // not original: guard chase stays in its leash
    bool modernLineClear(const Unit& u, std::int32_t ax, std::int32_t ay, std::int32_t bx, std::int32_t by) const;
    bool modernPlan(Unit& u);
    bool modernWantsStop(const Unit& u) const;
    bool modernPickFreeGoal(Unit& u);
    bool modernCanYield(const Unit& u) const;
    bool modernPullOver(Unit& u, const Unit& v);
    bool modernMovingVehicleNear(const Unit& u) const;
    void modernEnterCell(Unit& u, int nx, int ny);
    bool modernNearCellCentre(const Unit& u) const;  // not original: may ask for a carryall here
    const Unit* modernVehicleAt(int x, int y) const;
    void modernIndexVehicles();
    void applyModernFormations();
    struct FormationEntry {
        int side, index, x, y;
    };

    // movement.cpp
    void getNextSquare(Unit& u);
    void storeRoute(Unit& u, const PathPoint* p, int len);
    bool pickupCrate(Unit& u);  // UnitPickupCrate 0x49ebf0
    int freeCrateIndex() const;                     // GetFreeCrateIndex 0x44e790 (-1 = none)
    int crateTypeAt(int x, int y, int& index) const; // FUN_0044e970 (0xff = none)
    int getCrateFromMap(int x, int y);              // GetCrateFromMap 0x44e9d0 (0xb = none; consumes!)
    void recycleCrate(int index);                   // RecycleCrate 0x44f110
    void updateCrates();                            // FUN_0044ea70
    void spawnRandomCrate();                        // FUN_0044e7c0 / FUN_0044e800
    void makeUnitsStealthInRange(int x, int y, int side);  // MakeUnitsStealthInRange
    // Game__MainLoopFrame 0x44a54e colour loop: slots 0..nFixed-1 take `fixed` (the human
    // players; the original: one, gNetPlayerColor), the rest random unused colours.
    // `sides`: humans + computer players (the 7th / 8th side take the colours the original's 6 slots never draw).
    void assignSkirmishColours(const std::array<int, kMaxSides>& fixed, int nFixed, int sides);
    void applyTeams(const SkirmishSetup& setup, int humans);  // lobby teams -> diplomacy (multiplayer)
    bool rotateBody(Unit& u, int want);  // true while still turning
    void rotateTurret(Unit& u, int want);
    bool rotateFlyerBody(Unit& u, int want);
    void setInfantryAnim(Unit& u, int anim);
    void advanceInfantryAnim(Unit& u);
    void idleTurretWander(Unit& u);
    bool findFreeAdjacentSquare(int x, int y, const Unit& u, int side, int& outX, int& outY, int mode) const;
    void askUnitsOnTileToMoveAway(const Unit& caller, int x, int y);
    Unit* getUnitOnTile(int px, int py, int& sideOut, int& indexOut, bool skipCloaked);
    const Unit* getUnitOnTile(int px, int py, int& sideOut, int& indexOut, bool skipCloaked) const;
    Unit* getNextUnitOnTile(int x, int y, int side, int& index);
    bool unitOccupiesTile(const Unit& u, int x, int y) const;
    bool buildingOccupiesTile(const Building& b, int x, int y) const;
    bool unitIsMoving(const Unit& u) const;
    bool unitIsHiddenStealth(const Unit& u) const;
    bool unitCanTakeOrders(const Unit* u, bool fromPlayer) const;
    bool unitAutoTarget(Unit& u);
    void crushCheck(Unit& u);
    void crushInfantry(Unit& u, int killerSide, int killerIndex);

    // economy.cpp
    void updateCashDrip(Side& s);                                                 // 0x46c7d0
    void updateStorage();                                                         // 0x44abe0
    void updatePower();                                                           // 0x44aae0 / 0x46ca00
    void powerSpeech(int side);                                                   // its MySideID speech block
    void updateBuildingRepair();                                                  // 0x44a9f0
    int getRefineryIndex(int side);                                               // 0x4a5e80
    Building* nearestBuildingWithBehaviour(int x, int y, int side, int beh, int& ox, int& oy,
                                           bool operationalOnly = false);  // 0x4a5f80
    bool betterSpiceNearby(int& x, int& y) const;                                 // 0x44d970
    bool findOpenSpice(const Unit& u, int& x, int& y) const;
    bool findNearestSpice(const Unit& u, int& x, int& y);                         // 0x44d760
    bool findDriveOnTileNear(int side, int& x, int& y) const;                     // 0x49e290
    bool nearestFreeTile(int& x, int& y, int radius) const;                       // GetNearestFreeTileForUnit 0x4a60e0
    void carryallFreeTile(int& x, int& y) const;  // radius 8; "Delivery retries": then 16 and 32 (economy.cpp)
    void refineryDock(const Building& b, int& x, int& y) const;
    void updateMovingToHarvest(Unit& u);                                          // UpdateUnit case 9
    void updateHarvesting(Unit& u);                                               // case 10
    void updateMovingToRefinery(Unit& u);                                         // case 11
    void updateEnteringRefinery(Unit& u);                                         // case 12
    void updateUnloadingSpice(Unit& u);                                           // case 13
    void updateLeavingRefinery(Unit& u);                                          // case 14
    void updateAwaitingAirlift(Unit& u);                                          // case 16
    void harvesterAirliftCheck(Unit& u);                                          // LAB_004999dd
    bool airliftRequestPoint(const Unit& u) const;  // posSteps == 0 && !BlockToMarked (+ Modern: near a centre)
    void airliftRequested(Unit& u);                 // not original: a Modern vehicle stops where it asked
    int pickupQueuePos(const Side& s, const Unit& u) const;                       // CSide__GetQueuePos 0x46cca0
    bool addToPickupQueue(Side& s, const Unit& u, int pos, int priority);         // CSide__AddToQueue 0x46cd00
    int pickupEntryFor(const Side& s, const Unit& carryall) const;                // FUN_0046ce00
    void updatePickupQueue(Side& s);                                              // FUN_0046d180
    void updateDeliveries(Side& s);                                               // FUN_0046def0
    bool carryallDrop(Unit& u);                                                   // FUN_0049e3e0
    int carryallEntryPoint(int& x, int& y, int extra) const;                      // Carryall_GetEntryPoint 0x49e6b0
    int edgeEntryPoint(int& x, int& y, int edge) const;                           // not original (cheat reinforcements)
    // Maps above 255 (docs/large-maps.md "Flights on large maps"): how far from the drop / target tile flights start and end.
    static constexpr int kLargeFlightDistance = 40;
    static constexpr int kLargeDeathHandClimb = 40;  // ticks of the Death Hand's climb out of the palace on large maps
    int ornithopterEntryLarge(int& x, int& y, int tx, int ty, int k) const;     // not original (large maps)
    bool largeOrnithopterGone(const Unit& u) const;                               // not original (large maps)
    bool flyUnit(Unit& u, bool hover);                                            // FlyUnit 0x494fd0
    void updateCarryallIdle(Unit& u);                                             // UpdateUnit case 0 (beh 2/8)
    void updateFlyingDown(Unit& u);                                               // case 0x13
    void updateFlyingUp(Unit& u);                                                 // case 0x14
    void dragCargo(Unit& carryall);                                               // end of UpdateUnit
    void markFlyer(int x, int y, bool on);                                        // 0x49f370 / 0x49f330
    void initStarport(Side& s);                                                   // FUN_0046e7a0
    void updateStarport(Side& s);                                                 // FUN_0046ddc0
    void updateImperialTribute(Side& s);  // not original (the skirmish Emperor's "Imperial tribute")
    void queueDelivery(Side& s, int x, int y, int unitType, int type, int deployAction);
    void starportPick(int side, int type);                                        // ModelStarportPick 0x456fd0
    void starportUnpick(int side, int type);                                      // ModelStarportUnpick 0x4570d0
    void starportPurchase(int side);                                              // ModelStarportPurchase 0x457140
    void starportCancel(int side);                                                // ModelStarportCancel 0x4572f0
    bool starportRefund(Side& s);                                  // CSide__ReturnMoneyFromStarportOrder 0x46eac0
    void starportLost(Side& s);                                    // CSide__ReassignPrimaryBuilding, no starport left
    void frigateSpeech(Side& s, const Delivery& d);                // FUN_0046def0 FRIGATEINn countdown
    void homeViewPosition(int side, int& px, int& py) const;      // CSide_46CF10 (view top-left, pixels)
    void launchOrnithopters(int side, int homeX, int homeY, int tx, int ty);  // Ornithopter_LaunchStrike 0x49e770

    // cheats.cpp
    void processCheatOrder(const Order& o);
    void updateCheats();                       // hands backlog deliveries to free delivery slots
    // .MIS Reinforcement / Starport Delivery event body (FUN_00454120 cases 0/1): the first
    // free delivery slot of the side gets the units; returns the slot or -1 (all 10 busy).
    int startReinforcement(int side, int x, int y, const std::uint8_t* units, int count, int deployAction, int type);
    void setRallyPoint(int side, int buildingIndex, int x, int y);
    // A unit just added at a factory exit (or dropped at a starport): queue its rally move.
    void rallyUnitLeft(int side, int unitIndex, const Building& factory);
    void updateRally();  // moves units that have left their factory to its rally point
    // attack_move.cpp
    void processAttackMoveOrder(const Order& o);
    void cancelAttackMove(int side, int unitIndex);
    void updateAttackMoves();  // before ModelUpdate: engage / resume / guard at the destination
    // "Building placement: Push infantry" (production.cpp).
    bool pushesInfantry(int side) const { return pushInfantry_ && isHuman(side); }
    bool startPush(int side, int type, int x, int y);
    void updatePendingPlacements();
    // "Construction: On site" (on_site.cpp).
    enum class Placement { Mark, Build, Reach };
    enum class SiteGround { Free, Busy, Later, Never };
    bool setOnSiteRule(bool on);
    bool siteListed(int side, int type) const;
    bool siteCell(int x, int y) const {  // an unfinished building stands there
        const Cell& c = cell(x, y);
        return c.buildingIndex >= 0 && c.buildingSide >= 0 &&
               isSite(sides_[static_cast<std::size_t>(c.buildingSide)].buildings[static_cast<std::size_t>(c.buildingIndex)]);
    }
    bool wallSiteNear(int side, int x, int y, int before = -1) const;
    bool placementCheck(int side, int type, int x, int y, std::array<bool, 16>* tileOk, Placement mode, bool chained) const;
    SiteGround siteGround(int side, int index) const;
    void placeSite(int side, int type, int x, int y);
    void placeWalls(const Order& o);
    void siteSpeech(int side);
    void cancelSite(int side, int x, int y);
    void cancelSiteIndex(int side, int i);
    void dropSite(int side, const Site& s);
    void updateSites(int side);
    bool yardStands(int side) const;
    void dropWaitingSites(int side);
    void beginSite(Building& b);
    void finishSite(int side, Building& b);
    void assignPrimary(Side& s, Building& b);
    bool attackMoveAcquire(Unit& u, AttackMove& r);
    bool attackMoveFindShooter(const Unit& u, int& oSide, int& oIndex, bool& isBuilding);
    // order_queue.cpp
    void processQueueOrder(const Order& o);
    void cancelQueuedOrders(int side, int unitIndex);
    void updateOrderQueues();  // after the tick's orders: idle units start their next queued step
    void applyBuildOverrides(int side);        // end of updateIcons
    bool cheatProductionNoFactory(int side, ProductionSlot& q);  // allowed unit without a factory
    bool cheatDeliveryTarget(int side, int& x, int& y) const;

    // production.cpp
    int sideVersionOfUnit(const Side& s, int group, bool onlyIfNotListed) const;     // 0x46c570
    int sideVersionOfBuilding(const Side& s, int group, bool onlyIfNotListed) const; // 0x46c450
    std::uint32_t difficultyCostPercent(int side) const;                          // 0x4429b0
    std::uint32_t difficultySpeedPercent(int side) const;                         // 0x442960
    bool separateUnit(int type) const;
    int idleProducer(int side, int type) const;
    int producerForOrder(int side, int type, int factory) const;
    const FactoryQueue* lineFor(int side, int factory) const;
    void dropFactory(int side, int factory);
    void processProductionOrder(const Order& o);
    bool canUnitBeBuilt(int side, int type, bool specialOk) const;                // w_CanUnitBeBuilt 0x4430d0
    bool canSideUpgradeGroup(int side, int group) const;                          // 0x4431d0
    const Building* findUnitExitBuilding(int type, int side, int& sx, int& sy, int& tx, int& ty, bool needFree, int factory = kNoIndex) const;  // 0x442c20
    Building* findUnitExitBuilding(int type, int side, int& sx, int& sy, int& tx, int& ty, bool needFree, int factory = kNoIndex);
    bool footprintFree(int type, int x, int y) const;                             // FUN_00457740
    void buildingPick(int side, int type);                                        // ModelBuildBuildingPick 0x455fc0
    void constructionOrder(const Order& o);
    void advanceConstruction(int side);
    void buildingCancel(int side, int type);                                      // FUN_004560f0
    void placeBuilding(int side, int type, int x, int y, bool script = false);    // ProcessOrder 0x26
    void unitPick(int side, int type, FactoryQueue* line = nullptr);                                            // ModelBuildUnitPick 0x455510
    void unitCancel(int side, int type, FactoryQueue* line = nullptr);                                          // FUN_00455750
    void autoAdd(int side, int type, int n, FactoryQueue* line = nullptr);                                      // not original
    bool queueUnitAction(Order::Kind kind, int side, int type, int factory, int mode);
    void autoInfinite(int side, int type, FactoryQueue* line, bool cycle);
    void autoRemove(int side, int type, FactoryQueue* line, bool all);
    void autoCancelSlot(int side, int type, FactoryQueue* line = nullptr);                                      // not original
    void updateAutoQueue(int side, FactoryQueue* line = nullptr);                                               // not original
    void upgradePick(int side, int group);                                        // FUN_00457350
    void upgradeCancel(int side, int type);                                       // FUN_00457490
    void setBuildingAsPrimary(int side, int index);                               // 0x44b1f0
    void sellBuilding(int side, int index);                                       // FUN_00456ee0
    void autoPickSpecialWeapons();                                                // FUN_004466e0
    void updateProduction();                                                      // FUN_004467e0
    void productionAdvisories(int side);                                          // its MySideID advisory block
    std::uint32_t buildIncrement(int side, int type, bool building) const;
    bool productionStep(int side, ProductionSlot& q, std::uint32_t step, std::int32_t cost, bool paidMask16);
    void updateDeploying(Unit& u);                                                // UpdateUnit case 0x1c
    // PlayMentatSound 0x46f900 for `side` == the local player (the callers' MySideID checks):
    // recorded for every human side (single player: mySide only), tagged SoundEvent::side.
    void mentat(int side, const char* name, bool queue, int throttle = 0, int priority = 0) {
        if (!isHuman(side)) return;
        sounds_.push_back(mentatEvent(name, queue, throttle, priority));
        sounds_.back().side = side;
    }
    // UNITREADY for a unit of `unitType` (tagged SoundEvent::unitType; not part of the model state).
    void unitReadyMentat(int side, int unitType, int factory = kNoIndex) {
        const std::size_t n = sounds_.size();
        mentat(side, "UNITREADY", true);
        if (sounds_.size() > n) {
            sounds_.back().unitType = unitType;
            sounds_.back().factory = factory;
        }
    }
    static SoundEvent mentatEvent(const char* name, bool queue, int throttle = 0, int priority = 0) {
        SoundEvent e{-1, name};
        e.house = true;
        e.queue = queue;
        e.throttle = throttle;
        e.priority = priority;
        return e;
    }
    // Speech of a UI action (between ticks): reported with the next tick's sound events.
    void uiMentat(int side, const char* name, bool queue) {
        if (!isHuman(side)) return;
        uiSounds_.push_back(mentatEvent(name, queue));
        uiSounds_.back().side = side;
    }

    // shroud.cpp
    void updateShroudInRegion(int x0, int y0, int x1, int y1);  // UpdateShroudInRegion 0x44cd10 (x1/y1 exclusive)
    void updateShroudInRegionOf(int side, int x0, int y0, int x1, int y1);
    void revealBuildingType(int side, int type, int x, int y);  // FUN_0044e330 (for `side`'s shroud)
    void revealUnitsSlice();                                   // FUN_0044cff0 (1/8 of units per call)
    void revealUnitsSliceOf(int viewer, int slot);
    // One side's shroud bytes (shroud.cpp): Cell::shroud (mySide) or an MpState plane; empty
    // (false) for a side without a shroud.
    struct ShroudRef {
        Cell* cells = nullptr;
        std::uint8_t* plane = nullptr;
        explicit operator bool() const { return cells || plane; }
        std::uint8_t& at(std::size_t i) { return plane ? plane[i] : cells[i].shroud; }
    };
    ShroudRef shroudRef(int side);
    // Shared by the outcome rules (mission.cpp) and the computer-player hookup.
    bool hostileToHuman(int side) const;
    void revealTilesSeenByBuildingsAndUnits(int side);          // 0x49f4d0
    std::uint8_t circleMask(int r, int row, int col) const;     // CIRCLES.BIN mask entry
    void updateScreenShake();                                  // FUN_00446690

    // mission.cpp
    struct MisEvent {        // TEvent (72 bytes), decoded
        int x = 0, y = 0;    // +0 / +4 (low byte of coord_x[0] / coord_y[0])
        std::uint32_t value = 0;  // +8
        int numConditions = 0, type = 0, amount = 0, side = 0, arg2 = 0, arg3 = 0, arg4 = 0;  // +0xc..+0x12
        std::array<std::uint8_t, 12> conditionIndex{}, conditionNot{};  // +0x13 / +0x21
        std::array<std::uint8_t, 25> data{};  // +0x2f units (amount), message id u32 at data+21
    };
    struct MisCondition {    // TCondition (28 bytes), live state
        std::uint32_t val2 = 0, val1 = 0, value = 0;  // +0 / +4 / +8
        std::uint32_t coordX = 0, coordY = 0;         // +0xc / +0x10 (read as dwords by the original)
        float floatVal = 0;                           // +0x14
        int side = 0, type = 0, arg1 = 0, arg2 = 0;   // +0x18..+0x1b
    };
    void loadMissionEvents(const formats::MisFile& mission);  // Mission__LoadObjectives (events part)
    void coopHarvesterReplacement();                          // coop.cpp: the player's harvester replacement for the other humans
    void freeHarvesterCheck();                                // coop.cpp: "Free harvester when none left"
    void updateIdleHarvesters();                              // economy.cpp: "Idle harvesters: Back to work"
    int frigateStarport(const Side& s, const Delivery& d) const;  // economy.cpp: the starport a frigate flies to
    void splitStarportPurchase(Side& s, int first, int n);        // economy.cpp: "6 per starport" frigate loads
    std::uint32_t ruleBuildStep(std::uint32_t step) const {   // "Build speed" (production.cpp)
        return buildSpeedPercent_ == 100 ? step : step * static_cast<std::uint32_t>(buildSpeedPercent_) / 100u;
    }
    // coop.cpp: the timer period of the mission script's harvester replacement event for `side` (0 = none).
    std::uint32_t scriptedHarvesterPeriod(int side) const;
    bool harvesterOnItsWay(const Side& S) const;              // a harvester alive or in an active delivery
    void checkEvents();                                       // Mission__CheckEvents 0x453b90
    void executeEvent(const MisEvent& e);                     // FUN_00454120
    bool evaluateExists(int side, bool units);                // EvaluateIfBuildingsOrUnitsExistForSide 0x455290
    void evaluateAllExists();                                 // FUN_0044f770 (Game_Init)
    void playerDefeated(int side);                            // Map__PlayerDefeated 0x44c4f0
    void setDeadOrder();                                      // Map__SetDeadOrder 0x44c520
    void updateGameEnd();                                     // main loop win/lose block
    void uncloakRemainingStealthUnit();                       // 0x455480
    void resetEnemyForSide(int side, int target);             // CSide__ResetEnemyForSide
    void returnCredits(int side, std::int32_t amount);        // CSide_return_credits (rule returnCreditsToSpiceStorage)

    // mission_ext.cpp (community extended event system, ref: dune2000-sp-patches event-system/)
    friend struct ExtEventRunner;
    void extLoad(const formats::MisFile& mission);
    void extInitMap(const formats::MapFile& map, const formats::TileAtr& tileAtr);
    void extCheckEvents();                                    // Mod__HandleConditionsAndEvents (campaign part)

    // ai.cpp (computer player)
    friend struct AiController;                    // one method per original CAI function
    friend struct ModernAiController;              // ai_modern.cpp ("AI: Modern", not original)
    void aiInit(const formats::MisFile* mission);  // InitAI FUN_0041af50 + .MIS AI segment copy
    void aiDefaults(int side);                     // InitAI FUN_0041af50 for one side
    // Play as any side (not original; mission.cpp).
    void setupPlayAs(const formats::MisFile& mission);
    void setupYourHouse(int house);          // "Your house": swap the houses, before the map objects
    bool playAsHostile(int other) const;     // enemy of the human side either way (diplomacy 1)
    void missionOutcome(bool scriptWin);      // Mission Win / Fail events (10/11, extended ET_WIN/ET_LOSE)
    void checkPlayAsEnd();                    // elimination rules, after the mission's events
    void aiActivate(int side);                     // ActivateAI FUN_0041b250
    void aiUpdate(int side);                       // DoAI FUN_0041b610
    void aiDeliveryDone(int side, int delivery);   // UpdateUnit case 0x13: CAI__FindGroupForDelivery + group flags
    int aiBestSideToAttack(int side);              // CAI__GetBestSideToAttack 0x41cdf0 (used by the Modern AI)
    // ai_modern.cpp ("AI: Modern", not original): replaces DoAttackBuildings in DoAI while the rule is on.
    void modernAiUpdate(int side);
    void modernAiRelease(int side);                // berserk: hand the army back to the original AI
    bool modernAiSkipsHarvester(const Unit& attacker, const Unit& target) const;  // attack-move filter
    bool retargetAttackMove(int side, int unitIndex, int tileX, int tileY);       // move an attack-move's goal

    int width_ = 0, height_ = 0;
    std::vector<Cell> cells_;
    std::array<Side, kMaxSides> sides_{};
    std::array<std::array<std::uint8_t, kMaxSides>, kMaxSides> diplomacy_{};  // gDiplomacy, 1 enemy
    std::uint32_t gameTicks_ = 0;
    Random rng_;
    Rules rules_;
    // Imperial skirmish roster, rebuilt from the setup and optional save tail.
    std::shared_ptr<const ImperialRoster> ownTemplates_;
    int sardaukarDropType_ = -1, sardaukarIconType_ = -1;  // the drop's template index, the unit whose icon it shows
    void configureImperialRoster(bool withGuard);
    int mySide_ = 0;
    bool unlimitedObjects_ = false;              // saved (v8)
    int orderUnitLimit_ = kOrderUnitsOriginal;   // UI setting, not saved
    std::vector<Order> orders_;
    PathFinder pathFinder_;
    std::vector<SoundEvent> sounds_;
    std::vector<SoundEvent> uiSounds_;
    std::array<BattleEvents, kMaxSides> battleEvents_{};   // presentation only, never hashed or saved
    std::vector<WormMeal> wormMeals_;  // presentation only, like shots_
    std::vector<ShotEvent> shots_;  // render-only output (not saved, never read by the model)
    std::vector<TransferEvent> transfers_;  // render-only output of the last tick (transfer.cpp; not saved)
    void processGiveUnits(const Order& o);     // transfer.cpp
    void processSendCredits(const Order& o);
    Unit* transferUnit(int fromSide, int toSide, int index);
    int screenShakes_ = 0;
    int unitResponseType_ = -1, unitResponseKind_ = 0;
    formats::Vars defaultVars_{};
    bool lowMoneyWarned_ = false;  // DAT_00516480
    bool radarOnline_ = false;     // DAT_00516481
    bool lowPowerWarned_ = false, silosWarned_ = false;  // unused (speech repeat guard); kept for savegame

    // Shroud.
    std::int32_t revealCounter_ = 0;  // DAT_0054804c
    int screenShakeOffset_ = 0;       // DAT_005178d4
    // Mission.
    std::vector<MisEvent> events_;
    std::vector<MisCondition> conditions_;
    std::vector<MissionMessage> messages_;
    std::int32_t timerValue_ = -1;    // _gTimerValue
    bool win_ = false, lose_ = false, gameOver_ = false, endHandled_ = false;  // gWin, gLose, _GameOver, _bool_missionfailed
    std::array<std::uint8_t, kMaxSides> buildingsExist_{}, unitsExist_{};  // _gBuildingsExist / _gUnitsExist
    std::array<std::uint8_t, kMaxSides> persideFlags_{};  // _persideflags_6B8258
    std::array<int, kMaxSides> defeatOrder_{-1, -1, -1, -1, -1, -1, -1, -1};  // DAT_00797b70
    int defeatCount_ = 0;             // DAT_00797e38
    // Play as any side (not original): the mission's own player side (-1 = normal game) and the
    // sides seen hostile with objects since the start (bit per side; the elimination win needs one).
    int scriptSide_ = -1;
    std::uint8_t playAsHostiles_ = 0;
    // "Your house" (not original): the sides whose house changed (saved in the v19 tail, only when set).
    std::uint8_t houseSwapped_ = 0;
    // Several human sides (docs/multiplayer.md). Saved in the v11 multiplayer tail, present only
    // when `active` (single-player saves and hashes are unchanged). The single-player copies of
    // the per-side fields (Cell::shroud, lowMoneyWarned_, radarOnline_, win_/lose_) stay
    // mySide()'s; these hold the other human sides'.
    struct MpState {
        bool active = false;
        std::uint8_t humans = 0;                                  // bit per human side
        std::array<std::vector<std::uint8_t>, kMaxSides> shroud{};  // human sides except mySide
        std::array<bool, kMaxSides> lowMoneyWarned{}, radarOnline{};
        std::array<std::uint8_t, kMaxSides> outcome{};            // 0 playing, 1 won, 2 lost
        std::array<std::uint8_t, kMaxSides> endHandled{};
        std::uint32_t rules = 0;                                  // mp_rules bits (lobby rules)
        std::uint8_t coopPartner = 0xFF;                          // co-op own base: player 2's side (0xFF none)
    };
    // The mission's existence conditions with the co-op partner merged into the script side.
    bool buildingsExistFor(int side) const;
    bool unitsExistFor(int side) const;
    // Building / unit of `type` exists for `side`; co-op own base: the partner's side counts as the script side's
    // (MrChaser and strategyfun's co-op stream, E6V1: the partner captured the starport and the mission was lost).
    bool buildingTypeExistsFor(int side, int type) const;
    bool unitTypeExistsFor(int side, int type) const;
    void applyMpRules();
    bool orderAllowed(const Order& o) const;  // multiplayer: the lobby rules allow this order
    MpState mp_;
    int viewSide_ = -1;  // presentation only (setViewSide), not saved
    bool& lowMoneyWarnedOf(int side) { return (side & 7) == (mySide_ & 7) ? lowMoneyWarned_ : mp_.lowMoneyWarned[side & 7]; }
    bool& radarOnlineOf(int side) { return (side & 7) == (mySide_ & 7) ? radarOnline_ : mp_.radarOnline[side & 7]; }
    // Computer players.
    std::array<AiState, kMaxSides> ai_{};
    // Multiplayer start locations (_SpawnLocations 0x6d7ba8, _FreeSpawnLocations 0x782aa0).
    std::vector<std::array<int, 2>> spawnLocations_;
    std::vector<std::uint8_t> spawnUsed_;
    // Crates / spice blooms (gCrates 0x517b98) and _NumCratesAllowed (0 outside skirmish+crates).
    std::array<Crate, kMaxCrates> crates_{};
    std::vector<Particle> particles_ = std::vector<Particle>(kMaxParticles);
    int particleCount_ = 0;
    void addParticle(float x, float y, float vx, float vy, std::uint32_t life, std::uint16_t tile, int tpx, int tpy);  // 0x45d460
    void updateParticles();  // FUN_0045d4f0
    int numCratesAllowed_ = 0;
    bool netWorms_ = true;  // gNetWorms (skirmish/MP setup, not saved: a load rebuilds the world from the same setup); the Thumper needs it
    std::array<int, kMaxSides> playerColors_{-1, -1, -1, -1, -1, -1, -1, -1};
    std::array<std::int8_t, kMaxSides> sideDifficulty_{-1, -1, -1, -1, -1, -1, -1, -1};  // sideDifficulty (save v17 tail)
    CheatState cheats_;
    std::vector<RallyPoint> rallyPoints_;    // not original (rally.cpp)
    std::vector<RallyPending> rallyPending_;
    std::vector<AttackMove> attackMoves_;    // not original (attack_move.cpp); saved from v9
    std::vector<QueuedOrder> orderQueue_;    // not original (order_queue.cpp); saved in a marked tail
    bool dispatchingQueue_ = false;          // processOrder runs a queued step (keeps the list); never set between ticks
    // Modern movement (not original; modern_move.cpp): the switch is saved (v10: the world
    // section's modern tail); the rest is scratch rebuilt every tick, not saved.
    bool modernMovement_ = false;
    std::array<std::vector<FactoryQueue>, kMaxSides> factoryLines_;  // optional v28 tail
    std::array<std::vector<std::uint8_t>, kMaxSides> construction_;  // pending types, optional v28 tail
    bool factoryQueues_ = false;
    bool veterancy_ = false;
    void grantImperialRank(int side, int index);
    struct VeteranSource {
        int side = -1, index = -1;
        unsigned enemies = 0;
    };
    VeteranSource veteranSource(int side, int index);
    void creditDestruction(VeteranSource source, int victim, std::uint32_t value, const Unit* lost = nullptr);
    bool infantryTurns_ = false;           // "Infantry turns: On the move", optional world tail (v26)
    bool buildTopRow_ = false;               // not original (production.cpp); saved from v13 in the rules tail
    bool wallRepair_ = false;                // not original (production.cpp); saved from v20 in the rules tail
    bool ignoreLastHarvesters_ = false;      // "Last enemy units: Ignore harvesters"; saved from v22 in the rules tail
    bool wormsEatThumpers_ = false;          // "Worms eat thumpers"; saved from v23 in the rules tail
    bool freeHarvester_ = false;             // "Free harvester when none left"; saved from v24 in the rules tail
    bool noBuildingDecay_ = false;           // "Concrete: Not needed" (first "Building decay: Off"); saved in the Slon rules tail (save v29+ after integration)
    bool fireOnTheMove_ = false;             // "Firing on the move: On"; saved in the Slon rules tail
    // 0.0.7 rules (savegame.cpp kRules007Version tail, only when one is not Original):
    int buildSpeedPercent_ = 100;            // "Build speed" 100 / 150 / 200 / 300
    bool noMpOnlyUnits_ = false;             // "Multiplayer-only units: Off"
    bool idleHarvesters_ = false;            // "Idle harvesters: Back to work"
    bool smarterHarvesters_ = false;         // "Smarter harvesters" (SPCE world tail)
    bool repairAirlift_ = false;             // "Repair Pad airlift" (LIFT world tail)
    bool pushInfantry_ = false;              // "Building placement: Push infantry" (PUSH world tail; fits the padding)
    bool onSite_ = false;                    // "Construction: On site" (SITE world tail)
    std::array<std::vector<Site>, kMaxSides> sites_{};  // per side, in the order they were placed
    // "Idle harvesters": the idle harvesters seen so far, two words each: side << 16 | slot index, then the tick it was
    // first seen idle (economy.cpp updateIdleHarvesters; ordered by side and slot). Saved with the rule.
    std::vector<std::uint32_t> idleHarvesterSince_;
    // "Free harvester when none left": per side the tick it was first seen with a refinery and no harvester (0 = not
    // waiting); saved with the rule (v24).
    std::array<std::uint32_t, kMaxSides> freeHarvesterSince_{};
    // "Building placement: Push infantry": per side the building waiting for the soldiers to leave (saved with the rule).
    std::array<PendingPlacement, kMaxSides> pendingPlacement_{};
    int starportOrderLimit_ = 6;             // "Starport order limit": 6 original, 10/15/20, 0 Unlimited; saved from v21
    bool starportRetry_ = false;             // not original (economy.cpp); saved from v13 in its own tail
    bool modernAi_ = false;                  // not original (ai_modern.cpp); saved from v14 in the rules tail
    bool playAsCommander_ = false;           // new single-player Play as missions (v39)
    std::array<ModernAiArmy, kMaxSides> modernArmies_{};
    std::array<AllyPlan, kMaxSides> allyPlans_{};
    void processAllyOrder(const Order& o);
    int allyLeader(int side, AllyCommand task, int x, int y, int current) const;
    std::vector<int> spareAllyUnits(int ally) const;
    void giveUnits(const Order& o);
    void sendCredits(const Order& o);
    std::vector<std::int32_t> vehicleAt_;    // per cell: (side << 16 | index) + 1 of the vehicle there, 0 = none
    std::uint32_t vehicleAtTick_ = 0xFFFFFFFFu;
    std::vector<std::int32_t> astarG_, astarFrom_;  // A* scratch (per cell)
    std::vector<std::uint64_t> astarOpen_;
    std::vector<int> astarPath_;
    struct RouteCell {
        std::uint32_t seen = 0, terrainStamp = 0;
        int cost = 0;  // entry surcharge, or -1 if this vehicle cannot enter in this search
    };
    std::vector<RouteCell> astarSeen_;
    std::uint32_t astarStamp_ = 0;
    std::vector<FormationEntry> formationBatch_;  // move orders of this tick (consumed in the same tick)
    ExtMission ext_;
    ExtUiRequests extUi_;  // not saved
};

}  // namespace d2k::game
