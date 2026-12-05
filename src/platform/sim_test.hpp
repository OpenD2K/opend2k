#pragma once
// Headless checks run by `d2k --map NAME --simtest` (no window): movement of a vehicle and an
// infantry unit, a combat exchange, the harvest economy and production. Plus the --battle demo.

#include "platform/game_data.hpp"

namespace d2k::platform {

// Returns the process exit code (0 = all checks passed).
int runSimTest(const GameData& g);

// `d2k --mp-selftest [--map NPLAYn.MAP]` (docs/multiplayer.md): the lockstep core headless - two
// Worlds built from one multiplayer start (2 human sides + 1 computer player), each issuing only
// its own player's orders, exchanging the stamped order stream (scrambled arrival order) and
// comparing worldSyncHash every 100 ticks; then co-op shared command (two players, one side),
// peers whose local settings differ (the lobby rules must win), and a deliberate desync that the
// check must catch. `start` is the GameStart with a filled `mp`; `make` loads its data.
int runMpSelfTest(const GameData& g);

// `d2k --balance-probe --map NAME [--ticks N] [--pilot idle|ai] [--difficulty easy|normal|hard]
// [--seed N]` (docs/emperor-campaign.md 5.3): runs a mission headlessly and prints, to stdout,
// one row per 1000 ticks - the player's seat, the sides hostile to it and its allies (buildings,
// armed units and their cost, credits, units lost / killed) - then the marks a balance comparison
// needs: every scripted delivery, the first damage to a player object ("time to first attack"),
// the first losses, the enemy army's value over time, the credits the seat received, and the
// tick the mission ended. The same run on the reference original mission gives the numbers to
// compare with.
//   pilot idle: nobody gives the seat an order (what happens to a player who does nothing).
//   pilot ai:   the seat's own computer-player block of the .MIS is switched on for this run
//               (the original files and ours store a full block for the player's side too).
//   pilot rush: crude - every idle armed unit of the seat attacks the nearest enemy building
//               (unit when none is left); how long a mindless direct assault takes.
//   pilot hold: crude - the seat buys what its starport offers and can afford (Sardaukar first)
//               and gives no other order: what the bought units alone hold.
// None of them plays objectives (captures, a route, a retreat): those are judged in play.
struct ProbeOptions {
    enum Pilot { Idle, Ai, Rush, Hold, Build };
    int ticks = 30000;
    Pilot pilot = Idle;
    int difficulty = 1;      // gDifficultyLevel: 0 easy, 1 normal, 2 hard
    std::uint32_t seed = 0;  // != 0: reseeds the RNG after the mission is set up (variance checks)
    int pilotFrom = 0;       // rush / hold: the pilot gives its first order at this tick (--pilot-from N)
    int buildLimit = -1;     // pilot build: places at most this many buildings (--build-limit N; -1 = no limit)
    int assaultFrom = 0;     // > 0: from this tick on the seat also assaults like pilot rush (--assault-from N;
                             // with pilot hold: buy and hold, then attack)
    int strikeSide = -1;     // >= 0 with strikeFrom: from tick strikeFrom the seat's idle armed units attack the
    int strikeFrom = 0;      // nearest unit of this side while it has any (--strike-side S --strike-from N; E5's
                             // smugglers' den); the report marks when that side's units / buildings are gone
                             // and who owns the buildings around its start position at the end
};
int runBalanceProbe(const GameData& g, const ProbeOptions& o);

// Demo helper (--battle): every armed ground unit attacks the nearest enemy ground unit.
void orderBattle(game::World& world);
// --vfx-demo: before every tick, a weapon effects gallery around (cx, cy) world px: rows of
// shots of each weapon kind (gun, cannon, rocket, missile, artillery, devastator, deviator,
// sonic, bombs) and explosions (vehicle deaths with their wreck flash, Death Hand). Changes the
// world (debug / render checks only).
void vfxDemoTick(game::World& world, int cx, int cy);
// The demo scenes' placement checks (sim_test.cpp): a building only on free buildable ground (else moved to the
// nearest spot within 4 tiles that is, or skipped; a warning in the log), a unit only on a cell it can stand on,
// a move goal only on open ground. Dev / recording scenes only (--vfx-demo, D2K_BUILDUP).
bool demoBuildingFits(const game::World& w, int type, int x, int y);
bool demoUnitFits(const game::World& w, int type, int x, int y);
int demoAddBuilding(game::World& w, int side, int type, int x, int y, bool concrete, bool noFreeHarvester = true,
                    bool noConyardAnim = false);
int demoAddUnit(game::World& w, int side, int type, int x, int y);
void demoMove(game::World& w, int side, int index, int x, int y);

}  // namespace d2k::platform
