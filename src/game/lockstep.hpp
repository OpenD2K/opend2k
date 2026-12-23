#pragma once
// Multiplayer building blocks in the model (docs/multiplayer.md) - pure, deterministic, no
// network and no SDL: the order stream of a lockstep game (stamped orders in a canonical order,
// their wire encoding), the game start every peer builds the same World from, and the sync
// hash schedule. The network layer (src/net, Phase B) only moves what these produce.

#include "game/save_check.hpp"
#include "game/savegame.hpp"
#include "game/world.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <vector>

namespace d2k::game {

// Version of the start description + order encoding; peers with another one cannot play together.
// 39 (0.0.7): the 0.0.7 rules (mp_rules bits 26..30) and Shift-queued orders (Order::QueueOrder).
inline constexpr std::uint32_t kMpProtocol = 60;
// 61 is reserved for the replay work after 0.0.8 (as is save version 46).
// 60 (0.0.8): bit 5 "Construction: On site" of the second rules word (Order::CancelSite, Order::PlaceWalls); bit 4 "Wall
//     placement: Line" and Order::CancelWallLine are gone. 59 was test build 4.
// 59 (0.0.8), everything since 0.0.7's 50: HELLO / REJOIN name the active rules mods; the second rules word gets bit 1
//     "Repair Pad airlift", bit 2 "Smarter harvesters", bit 3 "Imperial Guard tank", bit 4 "Wall placement: Line"
//     (Order::CancelWallLine); MCVs in unit transfers of team skirmishes; Order::AskAlly; the extended queue builds single
//     orders before endless ones; Modern movement: a vehicle that heads straight for its target keeps doing so (no flipping
//     to a fan slot, owner report 2026-12-19).
//     51..58 were test builds between the two releases and are never used again, so no build can mix with one of them.
                                                // 50: E6V1 co-op: the mercenaries' allegiance events also apply to the co-op partner; 49: "Concrete: Not needed" (full health, no auto concrete, no concrete offered); 48: Astra 0.0.7 combined (ally call wheel AWARE signals and routes, lobby map limits, per-AI credits and starts, start kits, oversized order batches); 47: Modern movement: a guard no longer chases an enemy it cannot reach within its leash (World::modernGuardCanReach); 46: push-infantry-007 (GitHub #90): MpStart::rules2 / LobbySettings::rules2 on the wire; 45: large maps: Modern movement plans (A* cell index, 16-bit corners) above 255; 44: the Modern AI never sells its own buildings; 43: large maps: ornithopters and the Death Hand enter ~40 cells from the target; 42: AI: Modern 0.0.7 (flanks, home defence, allied waves, raids); 41: large maps (LobbyPlayer::maxMapSide, LobbySettings::mapSide); 40: fog of war (rule bit 31), 7th / 8th player colours; 39: QueueOrder, build speed / MP-only units / idle harvesters / shared starts / per-starport limit; 2: campaign co-op fields, pauses, leaver policy (Phase C); 3: co-op modes (own base);
                                                // 4: adaptive delay, pause configuration, resumed saves (startTick, absent players)
                                                // 5: co-op briefing phase (LobbyState::briefPhase, LobbyPlayer::briefDone, LobbySettings::briefing)
                                                // 6: content fingerprints in the lobby (LobbySettings::contentHash, LobbyPlayer::content / files), community maps and missions
                                                // 7: co-op cutscene rule (MpStart::cutscenes, LobbySettings::cutscenes, the lobby movie phase, NetControl::MovieDone)
                                                // 9: co-op partner houses 3 (Emperor) and 6 (Mercenaries) in the lobby rows and MpStart
                                                // 10: free player colours (MpPlayer::customRgb, LobbyPlayer::customRgb)
                                                // 8: in-lobby transfer of community content (net/file_transfer.hpp; LobbySettings::autoSendFiles / transfer, LobbyPlayer::xfer*)
                                                // 11: the "Sync day/night" rule (MpStart::dayNight, LobbySettings::dayNight); Unit::bornTick in the
                                                //     world section (save v12), so the sync hashes of older builds differ
                                                // 12: multiplayer-only units (Thumper, Grenadier, Stealth Raider, MP Sardaukar) are buildable in
                                                //     skirmish / multiplayer (UpdateIcons 0x46c0b0), so what the AIs and players build differs
                                                // 13: a Modern-movement MCV deploys where it stands instead of driving back to its stale
                                                //     rememberX/Y (updateDeploying), so a Modern game's deploy tick differs
                                                // 14: lobby rules "Starport: retry blocked deliveries" (mp_rules::kStarportRetry) and "Build on
                                                //     the top row" (kBuildTopRow); save v13 (rules tail in the sync hash when on)
                                                // 15: the extended unit queue in click order (issue #24): the same AutoAdd orders build in a
                                                //     different order than in older builds
                                                // 16: lobby rule "AI: Modern" (mp_rules::kModernAi, ai_modern.cpp; save v15)
                                                // 17: AI: Modern v2 (forward staging, convoys, threat avoidance; save v16)
                                                // 18: AI: Modern retreat sends damaged vehicles to a repair pad
                                                // 19: AI: Modern assault starts on contact; idle members attack the nearest building
                                                // 20: offline team skirmish: per computer player house / colour / AI difficulty (MpPlayer::aiHouse,
                                                //     aiColor, difficulty; LobbyPlayer::difficulty); save v17 (per-side difficulty tail)
                                                // 21: rule "retry blocked deliveries": a carryall delivery over an own building's exit
                                                //     tile retargets to the nearest free tile; co-op harvester replacement at the real dock
                                                // 22: player names, chat, room titles and lobby text are UTF-8 on the wire (clipped at a character
                                                //     boundary), non-ASCII room passwords hashed as UTF-8 unless CP1252 (Simplified Chinese, PR #72)
                                                // 23: lobby rule "Wall repair" (mp_rules::kWallRepair; save v20, rules tail bit 8 when on)
                                                // 24: lobby rule "Starport order limit" (mp_rules bits 11..13, an index into
                                                //     kStarportLimits; save v21, rules tail bit 16 + a byte when not 6)
                                                // 25: lobby rule "Last enemy units: Ignore harvesters" (mp_rules bit 14;
                                                //     save v22, rules tail bit 32 when on)
                                                // 26: lobby rule "Worms eat thumpers" (mp_rules bit 15; save v23, rules
                                                //     tail bit 64 when on)
                                                // 27: lobby rules "Enemy strength" (co-op; mp_rules bits 16..17: Normal /
                                                //     Co-op / Hard co-op, the computer players scaled at the start + bigger
                                                //     scripted waves) and "Free harvester when none left" (bit 18; save
                                                //     v24, rules tail bit 128 + the per-side wait ticks when on)
                                                // 28: "Back to lobby" after a match: the REJOIN message (a player returns to the
                                                //     same room), LobbyState::round on the wire (+1 per return to the lobby)
                                                // 29: the Emperor (house 3) as a skirmish / multiplayer house for human and
                                                //     computer rows (game::skirmishHouseValid; docs/play-as.md)
                                                // 30: lobby rule "Transfers to allies" (mp_rules bits 19..20; the GiveUnits /
                                                //     SendCredits orders) and the co-op awareness message (MsgType::Aware:
                                                //     placement, pings, camera; outside the order stream)
                                                // 31: a skirmish / multiplayer Emperor (house 3) no longer builds the Harkonnen
                                                //     palace (no Death Hand; owner 2026-12-10); its Imperial palace has the
                                                //     Sardaukar drop (a palace power, Order::SpecialWeapon behaviour 0xd0); its
                                                //     Guild favour (starport prices / frigate delay) and Imperial tribute
                                                // 32: "Infantry turns: On the move" (mp_rules bit 21)
                                                // 33: bullet setup math wraps like the original (projectiles.cpp; the old int overflow
                                                //     was undefined behaviour and built different bullets per compiler: a Mac / Windows desync)
                                                // 34: co-op pings practically unlimited (30 at once, then 20 a second), up to 32 per aware message (was 4)
                                                // 35: co-op own base: Building / Unit Exists count the partner (E6V1); Modern movement: a
                                                //     Devastator's self-destruct no longer drives back to its build cell first
                                                // 36: optional unit veterancy (rule bit 22, per-unit experience in the sync hash)
                                                // 37: per-building queues, bit 23 and the producer in unit orders,
                                                //     repeating turns and waiting buildings under the extended queue rule

// One player's order in the stream. Issued while the world shows gameTicks() == T, it runs in
// tick T + 1 + inputDelay on every peer. `player` is the issuing person (co-op shared command:
// several players command one side; for display and ordering only - the simulation sees the
// side), seq numbers that player's orders in issue order.
struct StampedOrder {
    std::uint32_t tick = 0;  // the tick it runs in (gameTicks() after that tick's ++)
    std::uint8_t side = 0;   // the commanded side (== order.side for every player order)
    std::uint8_t player = 0; // MpStart::players index of the issuer
    std::uint32_t seq = 0;
    World::Order order{World::Order::Stop, 0, kNoIndex, 0, 0};
};
// The canonical order: tick, side, player, seq. Every peer feeds a tick's orders to the world
// in this order, so the arrival order over the network never matters.
bool canonicalBefore(const StampedOrder& a, const StampedOrder& b);
void sortCanonical(std::vector<StampedOrder>& v);

// The Order field list of the save format (defined in savegame.cpp) - also the wire format.
void writeOrder(SaveWriter& w, const World::Order& o);
World::Order readOrder(SaveReader& r);
std::vector<std::uint8_t> encodeOrders(std::span<const StampedOrder> v);
std::vector<StampedOrder> decodeOrders(std::span<const std::uint8_t> data);  // throws SaveError

// The whole order stream of a game (every player): the lockstep queue of the ticks to come,
// and afterwards a replay. Kept sorted.
class OrderStream {
public:
    void add(const StampedOrder& o);
    void add(std::span<const StampedOrder> v);
    std::vector<World::Order> ordersFor(std::uint32_t tick) const;  // canonical order
    std::size_t size() const;
    std::vector<StampedOrder> all() const;
    void dropBefore(std::uint32_t tick);  // forget executed ticks (a replay keeps them)

private:
    std::map<std::uint32_t, std::vector<StampedOrder>> byTick_;
};

// Stamps the orders a peer's UI (or a script) queued on its world since the last call: takes
// them off the world (World::takeOrders) - they run only when the stream brings them back.
class OrderStamper {
public:
    explicit OrderStamper(std::uint32_t inputDelay = 0, int player = 0)
        : delay_(inputDelay), player_(static_cast<std::uint8_t>(player)) {}
    std::vector<StampedOrder> collect(World& w);
    std::uint32_t inputDelay() const { return delay_; }
    void setInputDelay(std::uint32_t d) { delay_ = d; }  // takes effect for later orders (never shrink below a sent tick)

private:
    std::uint32_t delay_ = 0;
    std::uint8_t player_ = 0;
    std::uint32_t seq_ = 0;
};

// One lockstep step: the stream's orders for the next tick into the world, then World::tick().
void stepWithStream(World& w, const OrderStream& s);

// ---------------------------------------------------------------------------------------
// The game start: what the host's lobby sends so that every peer builds an identical World.

// A participant. Players map to sides many-to-one: co-op shared command = several human players
// with the same `side` (one base, one credit pool; each their own camera and selection).
struct MpPlayer {
    std::string name;
    bool human = true;  // false: a computer player
    int side = -1;      // the side commanded; -1 = automatic (each human a new side, in order)
    int house = 0;      // 0 Atreides, 1 Harkonnen, 2 Ordos (computer players: chosen by the RNG as the original)
    int color = 0;      // 0..7, unique among the humans (with a free colour: the nearest preset)
    int team = 0;       // 0 none; equal non-zero teams are allies
    int spawn = -1;     // start location (map order), -1 = automatic
    int peer = -1;      // which peer plays this side (network layer); -1 = computer
    // A game resumed from a multiplayer save (MpStart::startTick > 0): nobody took this player's place in the
    // lobby (the session treats the player as left at the start: the computer takes the side over), and the
    // pauses the player had already used.
    bool absent = false;
    int pausesUsed = 0;
    std::uint32_t customRgb = 0;  // free colour 0x00RRGGBB (formats/colour_ramp.hpp); 0 = the preset `color`
    // Protocol 20 (team skirmish): a computer player's house 0..2, colour 0..7 and AI difficulty 0..2 chosen in
    // the lobby; -1 = the original's choice (house / colour drawn by the RNG, difficulty = MpStart::difficulty).
    int aiHouse = -1, aiColor = -1, difficulty = -1;
    int aiCredits = -1;  // computer's initial cash, -1 follows its difficulty
};

// The pause rules of a multiplayer game (docs/multiplayer.md "Tactical pause"): the shared pause always stops
// the game for everybody; the host's lobby picks who may pause, how often, for how long, and (with the
// tactical-pause rule) whether orders may be given while paused.
enum class PauseWho : std::uint8_t { Anyone = 0, Consent = 1 };
inline constexpr int kUnlimitedPauses = -1;  // MpStart::pausesPerPlayer
// Adaptive input delay bounds (ticks).
inline constexpr std::uint32_t kMinInputDelay = 2, kMaxInputDelay = 20;

// The host's gameplay options are lobby rules (mp_rules bits in world.hpp; docs/multiplayer.md
// "Lobby rules"): equal for every player, carried here and stored in the World.

// The co-op lobby rule "Cutscenes" (docs/multiplayer.md "Cutscenes"): none / each player watches the
// briefing movie on their own / the intro (and the victory or defeat movie) plays for everybody together.
enum class CoopCutscenes : std::uint8_t { Off = 0, Each = 1, Together = 2 };
// MpStart::dayNight: the lobby rule "Sync day/night" (Off) and the time of day the shared cycle starts at.
inline constexpr std::uint8_t kDayNightOff = 0, kDayNightDay = 1, kDayNightDusk = 2, kDayNightNight = 3, kDayNightDawn = 4;

struct MpStart {
    std::uint32_t protocol = kMpProtocol;
    std::string map;         // multiplayer map file, e.g. "4PLAY1.MAP" (MultiplayerMaps.ini)
    std::string tileset;     // tileset override ("" = the map table's)
    std::uint32_t seed = 1;  // srand of the game (SkirmishSetup::seed)
    std::vector<MpPlayer> players;  // humans first (their sides 0..n-1), computer players after
    int techLevel = 7;
    std::uint32_t startingCredits = 5000;
    int unitCount = 10;
    int readyBases = 0;  // Skirmish start kit, independent of the army size (game/start_kit.hpp).
    int worms = 1;
    int difficulty = 1;      // the computer players' default difficulty (MpPlayer::difficulty) and the humans' cost/speed level
    bool crates = false;
    std::uint32_t rules = 0;  // mp_rules bits (World::setMpRules); cheats are always off
    std::uint32_t rules2 = 0;  // mp_rules2 bits (not original; the first word is full): GameStart rules, not MpState
    int gameSpeed = 100;      // Settings::gameSpeed of the host: ticks per second for everyone
    std::uint32_t inputDelay = 6;   // ticks between issuing and running an order (adaptive later)
    std::uint32_t syncEvery = 100;  // worldSyncHash compared every N ticks
    std::uint64_t dataHash = 0;     // fingerprint of the rules files the host loaded (must match)
    // Co-op campaign mission (Phase C; docs/multiplayer.md "Co-op"): `mission` set = a campaign map
    // ("A4V1.MAP") instead of the skirmish `map`; the humans' `side`s are explicit (the mission's
    // player side `missionSide`, and an allied side for "take an ally"). `campaignId` = a community
    // campaign (the Emperor campaign) whose data folder holds the mission ("" = the original campaign).
    std::string mission;
    std::string campaignId;
    int missionSide = -1;
    int pausesPerPlayer = 3;  // pause requests each player may make (0 = none)
    CoopCutscenes cutscenes = CoopCutscenes::Together;  // co-op missions only; Together = the end movie waits for every human too
    bool leaverAi = true;     // a leaver's side (nobody left on it) is taken over by the computer player; else idle
    // Co-op mode of a campaign mission (game/coop.hpp): Shared / Ally (player 2's side = the ally) / OwnBase
    // (player 2's side = a free slot, its MCV at coopSpawnX/Y; set up by applyMpCampaign on every peer).
    CoopMode coopMode = CoopMode::Shared;
    int coopSpawnX = -1, coopSpawnY = -1;
    // Protocol 4. `inputDelay` is where the adaptive delay starts (adaptiveDelay; else fixed for the game).
    bool adaptiveDelay = true;
    // Pause rules: who may pause (anyone / with every other player's consent), the longest pause in seconds
    // before it ends by itself (0 = no limit), whether orders may be given while paused (only with the
    // tactical-pause rule; they run after the resume, stamped like any other order).
    PauseWho pauseWho = PauseWho::Anyone;
    int pauseMaxSec = 0;
    bool pauseOrders = true;
    // A game resumed from a multiplayer save: the save's tick (the World is the save's world state) and the
    // content hash of that save (game::MpSave::contentHash; every peer loads its own copy). 0 = a new game.
    std::uint32_t startTick = 0;
    std::uint64_t saveHash = 0;
    // Protocol 10. Lobby rule "Sync day/night" (render only, never the simulation): 0 = Off, each player's own
    // Time of day setting; else every player sees the same Cycle clock, started at kDayNightDay / Dusk / Night / Dawn
    // and moved by the game tick (render::syncedCycleSeconds).
    std::uint8_t dayNight = 0;

    int humanCount() const;                 // human PLAYERS
    int sideOf(int player) const;           // the side a player commands (resolves side = -1)
    int humanSideCount() const;             // distinct human sides (skirmish: sides 0..n-1)
    std::uint8_t humanMask() const;          // bit per human side (skirmish: sides 0..n-1)
    bool campaign() const { return !mission.empty(); }
    int coopPartnerSide() const;            // own base: player 2's side (-1 otherwise)
    bool unlimitedPauses() const { return pausesPerPlayer < 0; }
    bool tacticalPause() const { return (rules & mp_rules::kTacticalPause) != 0; }
    // Orders given while the game is paused are kept (tactical pause + pauseOrders), else dropped.
    bool ordersWhilePaused() const { return tacticalPause() && pauseOrders; }
};
std::vector<std::uint8_t> encodeStart(const MpStart& s);
MpStart decodeStart(std::span<const std::uint8_t> data);  // throws SaveError
// The World construction parameters (World(map, mission, ..., SkirmishSetup)).
SkirmishSetup skirmishSetupOf(const MpStart& s, const formats::TechPos* techPos);
// A co-op campaign start on a world built with World(map, mis, ..., s.missionSide, -1, s.difficulty):
// own base (player 2's side, MCV + TECHPOS escort), the enemy scaling (World::coopScaleEnemies by the lobby's Enemy
// strength), the human sides (their computer
// players off, own shroud planes revealed now) and the lobby rules.
void applyMpCampaign(World& w, const MpStart& s, const formats::TechPos* techPos = nullptr);
// (The lobby rules travel in SkirmishSetup::mpRules: the World applies them itself.)

// ---------------------------------------------------------------------------------------
// The lockstep core without a network: two peers in one process, each with its own World built
// from the same start, each issuing orders only for its own side, exchanging stamped orders
// (the second peer receives them in a scrambled order) and comparing worldSyncHash every
// `compareEvery` ticks. game_test and `d2k --mp-selftest` run it.

struct LockstepPairReport {
    bool ok = false;
    std::string error;
    int ticks = 0, checks = 0, orders = 0;
    std::uint64_t finalHash = 0;
    int divergedAt = -1;  // first compared tick with different hashes
};
// `peerSides[k]`: the side peer k (= player k) commands; equal sides = co-op shared command.
// `script(w, side, player, step)` issues that player's orders on that peer's world.
// `sabotageTick` > 0: peer 1 alone gets one extra order at that tick (the check must catch it).
using PeerScript = std::function<void(World&, int side, int player, std::uint32_t step)>;
LockstepPairReport runLockstepPair(const WorldFactory& make, std::array<int, 2> peerSides, int ticks,
                                   std::uint32_t inputDelay, int compareEvery, const PeerScript& script,
                                   int sabotageTick = 0);

}  // namespace d2k::game
