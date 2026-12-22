#pragma once
// The lockstep loop over a Transport (docs/multiplayer.md "Phase B", "Mesh, adaptive delay"): sits between the
// frontend session and the World. No SDL, no clock of its own (the caller passes milliseconds), no sockets.
//
// Per frame:   poll(now) -> collect(world) -> while ticks are owed and canTick(world): step(world)
//              -> flush(now)
// - Every local tick closes this player's order batches up to tick gameTicks()+1+inputDelay (possibly
//   empty: "nothing from me for tick T", so silence means "late"), and sends them.
// - Each datagram carries every batch the neighbour has not acknowledged yet (redundant resends)
//   plus this peer's acks (per player: the last tick with every batch present), a time stamp and the echo
//   of the neighbour's (round-trip times), and this peer's tick (pacing).
// - Topology: a mesh. Every peer has a link to every other peer and sends each one every batch it lacks -
//   its own and the others' (so a broken direct path is bridged by any third peer). Nobody is special
//   once the game runs: any player, the host included, may leave and the others play on.
// - Tick T runs when every active human player's batch for T is here.
// - Every syncEvery ticks the worldSyncHash is exchanged; a mismatch stops the game everywhere
//   (Desync) and the report (world state at that tick + every executed order) can be written.
// - Leave: the leaver's last batch tick L is announced; ticks after L do without that player. Decisions
//   nobody announced (a silent peer is dropped, the computer takes a side over, the input delay changes)
//   are made by the *authority*: the lowest player still in the game (the host until it leaves).
// - Input delay: adaptive (MpStart::adaptiveDelay): the authority measures the worst round trip + jitter
//   of every peer and stamps "delay = D" into its batch for tick T; every peer switches in tick T.
// - Pacing: a peer ahead of the slowest peer slows its tick rate a little (paceFactor) instead of running
//   into hard waits.

#include "game/lockstep.hpp"
#include "game/replay.hpp"
#include "net/map_ping.hpp"
#include "net/transport.hpp"

#include <cstdint>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace d2k::net {

inline constexpr std::uint32_t kNever = 0xFFFFFFFFu;

struct NetLink {
    int peer = -1;    // transport peer id
    int player = -1;  // the MpStart player behind it (a mesh: one link per other human player)
    std::vector<std::uint8_t> startMsg;  // host: the START datagram, resent when that client says HELLO again
};

struct NetConfig {
    game::MpStart start;
    int localPlayer = 0;
    bool host = false;
    std::vector<NetLink> links;
    std::uint32_t timeoutMs = 15000;       // silence after which a peer counts as gone
    std::uint32_t startTimeoutMs = 90000;  // before a peer's first packet (it is still loading)
    std::uint32_t waitNoticeMs = 1000;     // "waiting for ..." shows after this long
    std::uint32_t ticksPerSecond = 60;     // the game's tick rate (pacing, the adaptive delay; equal on every peer)
    // Both peers live in this process and share one clock (split screen, net/local_pair.hpp). The input delay may be 0,
    // silence never drops a player, nobody is "waited for", leaving is done at once. Never on the wire.
    bool sameProcess = false;
};

struct NetEvent {
    enum class Kind {
        PlayerLeft, PlayerDropped, Chat, Desync, Ended, Paused, Resumed, Surrendered, AiTakeover, Ping,
        DelayChanged,    // x = the new input delay (ticks), y = the tick it applies from
        PauseRequested,  // player asks for a pause (PauseWho::Consent): the others accept or decline
        MovieDone,       // player finished (or skipped) the end-of-mission movie (Cutscenes: Together); x = the tick
        PauseDeclined,   // player = who declined (-1: nobody answered in time), side = the requester
        SaveGame,        // player asked for a save after tick x: save now (resumeStart()), then saveDone()
    } kind;
    int player = -1;   // who (left / dropped / chat author / pauser / surrendering player / pinger)
    std::string text;  // chat text, reason ("time" on Resumed: the pause reached its time limit here)
    int side = -1;     // Surrendered / AiTakeover: the side
    int x = 0, y = 0;  // Ping: map pixels; Paused / AiTakeover / Surrendered / PauseRequested / PauseDeclined: x = the tick
    PingMark mark{};
};

// Stamped events, carried in a player's order batch for tick T (so every peer applies them in the same
// tick): Pause (every peer stops after tick T; any player resumes), Surrender (the player's side gives up:
// World::surrender before tick T's orders), AiTakeover (World::aiTakeover of a side whose players all left;
// issued by the authority), SetDelay (the input delay from tick T on; the authority), Save (every peer
// writes the same save after tick T), PauseRequest / PauseVote (a pause that needs every player's consent).
struct NetControl {
    enum Kind : std::uint8_t { Pause = 1, Surrender = 2, AiTakeover = 3, SetDelay = 4, Save = 5, PauseRequest = 6, PauseVote = 7, MovieDone = 8 };
    std::uint8_t kind = 0;
    // Surrender / AiTakeover: the side; SetDelay: the delay; Pause / PauseRequest: the pause count the issuer saw
    // (low 8 bits; a pause that happened since voids it); PauseVote: 0x80 = yes | the requesting player.
    std::uint8_t arg = 0;
};

struct DesyncReport {
    std::uint32_t tick = 0;          // the compared tick whose hashes differ
    std::string detail;              // who noticed, with which hashes
    std::uint32_t snapshotTick = 0;  // the world state below is of this tick (= tick when available)
    std::vector<std::uint8_t> world;   // saveWorldState at snapshotTick
    std::vector<std::uint8_t> orders;  // encodeOrders(every order executed so far)
    std::vector<std::uint8_t> start;   // encodeStart
    int localPlayer = 0;
    std::uint64_t localHash = 0;
    int peerPlayer = -1;
    std::optional<std::uint64_t> peerHash;  // present when we compared the hashes ourselves
};

class NetSession {
public:
    enum class State { Running, Leaving, Desync, Ended };

    NetSession(Transport& t, NetConfig cfg, std::uint64_t nowMs);

    void poll(std::uint64_t nowMs);
    void collect(game::World& w);
    // Group repair must skip toggles in transit, including those from a
    // shared commander that have already reached this client.
    std::vector<int> pendingRepairs(int side, game::RepairGroup group) const;
    bool canTick(const game::World& w) const;
    // Collects the World's orders and closes this player's batch for tick gameTicks()+1+delay. step() calls it too; a second
    // call before the tick adds nothing.
    void closeTick(game::World& w);
    void step(game::World& w);  // only when canTick
    void flush(std::uint64_t nowMs);

    // Leave the game: no more batches; flush() keeps telling the others until they know (or 2 s).
    void leave(std::uint64_t nowMs);
    bool leaveDone(std::uint64_t nowMs) const;
    void sendChat(const std::string& text);
    // A map ping (Alt+click, the ping key): an AWARE event for the allies (sendAwarePing at the last poll / flush time).
    bool sendPing(int px, int py, const PingMark& mark = {});

    // Co-op awareness (docs/multiplayer.md section 17; presentation only): MsgType::Aware datagrams OUTSIDE the lockstep
    // order stream - never part of a batch, never acknowledged, never read by the simulation or the sync hash. Sent only
    // to the allied players (alliedPlayer): this player's building placement (type + tile, on change, at most 10 per
    // second), its camera rectangle (at most 4 per second) and its pings (sent again for about a second).
    // A ping that arrives is a NetEvent::Ping. Quick points and annotated pings have separate rate limits.
    struct PartnerView {
        bool known = false;
        std::uint64_t heardMs = 0;  // local clock of the last datagram
        int placeType = -1, placeX = 0, placeY = 0;  // building type in placement mode (-1: none) and the tile
        int camX = 0, camY = 0, camW = 0, camH = 0;  // world pixels (camW 0: unknown)
    };
    void setAwareness(int placeType, int placeX, int placeY, int camX, int camY, int camW, int camH);
    bool sendAwarePing(int px, int py, std::uint64_t nowMs, const PingMark& mark = {});
    const PartnerView& partnerView(int player) const;
    bool alliedPlayer(int player) const;  // a human sharing this player's side, its lobby team, or a co-op mission
    std::uint64_t awareSent() const { return awareSent_; }
    // Phase C: pause (stamped into this player's next batch; refused when the pauses are used up),
    // resume (any player; not stamped: resuming only lets the ticks run on, the same ticks everywhere),
    // surrender of this player's side, and the host's "drop" of a player it waits for.
    // With PauseWho::Consent requestPause() asks the others (PauseRequested); they answer with votePause.
    bool requestPause();
    void requestResume();
    void votePause(bool yes);
    void surrender();
    bool drop(int player);  // the authority: drop a player it waits for
    bool requestSave();     // stamped: every peer saves after the same tick (NetEvent::SaveGame)
    // After a SaveGame event no tick runs until the caller has written the save (the world is exactly the
    // world after that tick on every peer) and calls saveDone().
    // Cutscenes: Together at the end of a co-op mission: this player's movie is over (stamped into the next batch, so
    // every peer learns it in the same tick). movieDone(p) is true for a player who reported, and for one who left.
    void sendMovieDone();
    bool movieDone(int player) const;
    bool saveDue() const { return saveDue_; }
    void saveDone() { saveDue_ = false; }
    bool paused() const { return paused_; }
    int pausedBy() const { return pausedBy_; }
    int pausesLeft(int player) const;  // kUnlimited when MpStart::pausesPerPlayer < 0
    static constexpr int kUnlimited = 9999;
    // A pending consent request: the requesting player (-1: none), whether this peer has answered it.
    int pauseRequester() const { return request_.player; }
    bool pauseVoted() const { return voted_ || request_.player == cfg_.localPlayer; }
    // Milliseconds until the pause ends by itself (MpStart::pauseMaxSec), -1 = no limit / not paused.
    std::int64_t pauseTimeLeftMs(std::uint64_t nowMs) const;
    // The current input delay (ticks) and this peer's tick-rate factor (1 = the game speed; < 1: ahead of the
    // slowest peer, slow down a little; > 1: behind, catch up a little).
    std::uint32_t inputDelay() const { return delay_; }
    double paceFactor(std::uint64_t nowMs) const;
    // The smoothed round trip to that player's machine in ms (-1 unknown; 0 for the local player).
    int rttMs(int player) const;
    // Whether this peer makes the decisions nobody announced (the lowest player still in the game).
    bool authority() const;
    // The start a save of this moment resumes from (startTick = the last executed tick, the delay now, every
    // player's used pauses, the players who left marked absent).
    game::MpStart resumeStart() const;
    // The game so far as a replay (start, executed orders, applied records, sync hashes; endTick = the last
    // executed tick). The caller adds endHash, the title and - for a resumed save - the start world.
    game::Replay replay() const;
    // The orders of the tick that ran last (co-op: who ordered which unit, for the partner markers).
    const std::vector<game::StampedOrder>& lastTickOrders() const { return lastTick_; }
    // How long this peer has waited for the next tick (0 = not waiting).
    std::uint64_t waitingMs(std::uint64_t nowMs) const { return waiting_ ? nowMs - waitSince_ : 0; }
    // The players this peer is waiting for (indices).
    std::vector<int> waitingPlayers() const;
    // Test hook: an order only this peer executes at its next step (a deliberate desync).
    void sabotageNextTick(const game::World::Order& o) { sabotage_.push_back(o); }

    State state() const { return state_; }
    const std::string& endReason() const { return endReason_; }
    int localPlayer() const { return cfg_.localPlayer; }
    int localSide() const { return cfg_.start.sideOf(cfg_.localPlayer); }
    const game::MpStart& start() const { return cfg_.start; }
    const std::string& playerName(int p) const;
    // Names of the players this peer has waited for longer than waitNoticeMs ("" = not waiting).
    std::string waitingFor(std::uint64_t nowMs) const;
    std::vector<NetEvent> takeEvents();
    const DesyncReport* desync() const { return state_ == State::Desync ? &report_ : nullptr; }
    int syncChecks() const { return checks_; }
    std::uint32_t lastSyncTick() const { return lastSyncTick_; }
    std::uint64_t hashAt(std::uint32_t tick) const;  // a local sync hash still kept, else 0
    bool leftGame(int player) const { return leftAt_[static_cast<std::size_t>(player)] != kNever; }
    // A joiner: the host told this machine it closed the room (REJECT from the host's link: it left for the menu
    // instead of the lobby), so "Back to lobby" has nowhere to go.
    bool hostClosed() const { return hostClosed_; }
    std::uint32_t executedTick() const { return executedTick_; }
    std::uint32_t received(int player) const { return have_[static_cast<std::size_t>(player)]; }
    // Every link has acknowledged our batches up to `tick` (headless: safe to stop).
    bool peersHave(std::uint32_t tick) const;

private:
    struct LinkState {
        NetLink link;
        std::vector<std::uint32_t> ack;      // per player: the neighbour's contiguous batches
        std::vector<std::uint32_t> chatAck;  // per player: chat lines it has
        std::vector<std::uint32_t> leftEcho; // its view of leftAt (to know our leave arrived)
        std::map<std::uint32_t, std::uint64_t> hashes;  // its sync hashes not yet compared
        std::uint32_t comparedUpTo = 0;
        std::uint64_t lastHeard = 0, lastSent = 0;
        bool dirty = false;
        bool heard = false;
        // Round trip: its last time stamp (echoed back), when it came; the smoothed round trip and its
        // variation (ms, -1 unknown); its tick when last heard (pacing); its own worst round trip / jitter.
        std::uint32_t theirStamp = 0;
        std::uint64_t theirStampAt = 0;
        double srtt = -1, rttVar = 0;
        std::uint32_t theirTick = 0;
        std::uint64_t theirTickAt = 0;
        int reportRtt = -1, reportJitter = 0;
    };
    void handleTick(LinkState& l, std::span<const std::uint8_t> d, std::uint64_t now);
    void markLeft(int player, std::uint32_t tick, NetEvent::Kind why, const std::string& reason);
    void enterDesync(std::uint32_t tick, const std::string& detail, int peerPlayer, std::optional<std::uint64_t> peerHash = {});
    void end(const std::string& reason);
    void compare(LinkState& l, std::uint32_t tick, std::uint64_t theirs);
    std::vector<std::uint8_t> buildPacket(const LinkState& l, std::uint64_t now, bool periodic) const;
    bool humanActive(int p) const;
    bool activeAt(int p, std::uint32_t tick) const;  // a human still playing in that tick
    bool canPause(int p) const;
    void applyPause(int p);
    void checkResume();
    void checkTakeovers(const game::World& w);  // the authority: AI takeover of sides nobody plays any more
    void evaluateDelay(std::uint64_t now);        // the authority: stamps a new input delay when needed
    std::uint32_t dropTick(int player) const;     // a silent player's last tick: the most anyone has of it
    int players() const { return static_cast<int>(cfg_.start.players.size()); }

    Transport& t_;
    NetConfig cfg_;
    State state_ = State::Running;
    std::string endReason_;
    bool hostClosed_ = false;
    game::OrderStamper stamper_;
    std::vector<game::StampedOrder> pending_;  // stamped for the next batch this peer closes
    std::vector<game::World::Order> sabotage_;
    struct Batch {
        std::vector<game::StampedOrder> orders;
        std::vector<NetControl> controls;
    };
    std::vector<std::map<std::uint32_t, Batch>> batches_;  // per player, by tick
    std::vector<NetControl> pendingControls_;          // for the next batch this peer closes
    std::uint32_t delay_ = 6;          // the input delay now
    std::uint32_t lastClosed_ = 0;     // this player's last closed batch
    bool delayInFlight_ = false;       // (authority) a SetDelay is on its way
    bool raiseSeen_ = false;           // (authority) the last look already wanted a longer delay
    std::uint64_t lastDelayEval_ = 0, lowerSince_ = 0;
    bool paused_ = false;
    int pausedBy_ = -1;
    std::uint32_t pauseEpoch_ = 0;                // pauses applied so far (the same on every peer)
    std::uint64_t pausedAtMs_ = 0;                // local clock when this peer applied the pause (0: not yet seen)
    bool pauseClock_ = false;                     // the pause was applied: start its clock at the next poll / flush
    std::vector<std::uint32_t> resumeWanted_;     // per player: the pause epoch it asked to resume (max-merged)
    std::vector<int> pausesUsed_;                 // per player (applied pauses)
    struct Request {
        int player = -1;                // the requester (-1: no request)
        std::uint32_t tick = 0;         // applied in this tick
        std::vector<bool> yes;          // per player
    } request_;
    bool voted_ = false;                          // this peer answered the current request
    std::vector<bool> movieDone_;                 // per player: a MovieDone record ran
    bool saveDue_ = false;                        // a save record ran: the caller saves before the next tick
    std::vector<bool> tookOver_;                  // per side: an AI takeover was issued by this peer
    std::vector<game::StampedOrder> lastTick_;
    std::vector<std::uint32_t> have_;    // per player: every batch up to this tick is here
    std::vector<std::uint32_t> leftAt_;  // per player: last tick with their orders (kNever: playing)
    std::vector<std::vector<std::string>> chat_;  // per author, in order (index + 1 = line number)
    std::map<std::uint32_t, std::uint64_t> localHashes_;
    std::vector<std::pair<std::uint32_t, std::uint64_t>> hashLog_;  // every sync hash (the replay)
    std::vector<game::MpRecord> records_;                            // every applied record (the replay)
    std::deque<std::pair<std::uint32_t, std::vector<std::uint8_t>>> snapshots_;  // last few sync ticks
    std::vector<game::StampedOrder> executed_;
    std::vector<LinkState> links_;
    std::vector<NetEvent> events_;
    DesyncReport report_;
    bool newData_ = true;
    std::uint32_t desyncTick_ = 0;
    int checks_ = 0;
    game::SaveWriter hashScratch_;
    std::uint32_t lastSyncTick_ = 0;
    std::uint32_t executedTick_ = 0;
    mutable std::uint64_t waitSince_ = 0;
    mutable bool waiting_ = false;
    mutable double paceSmooth_ = 1.0;  // paceFactor() eased over calls
    std::uint64_t leaveAt_ = 0;
    // Co-op awareness (presentation only).
    void sendAware(std::uint64_t now);
    void handleAware(LinkState& l, std::span<const std::uint8_t> d, std::uint64_t now);
    int placeType_ = -1, placeX_ = 0, placeY_ = 0, camX_ = 0, camY_ = 0, camW_ = 0, camH_ = 0;
    bool awareDirty_ = false, camDirty_ = false;
    std::uint16_t awareSeq_ = 0, nextPingId_ = 1;
    std::uint64_t lastAwareSend_ = 0, lastCamSend_ = 0, lastNow_ = 0, awareSent_ = 0;
    PingBudget pingBudget_;
    struct MyPing {
        std::uint16_t id;
        int x, y;
        std::uint64_t at;
        PingMark mark{};
    };
    std::vector<MyPing> myPings_;
    std::vector<PartnerView> views_;            // per player
    std::vector<int> viewSeq_, viewPingId_;     // per player: the last datagram / ping id seen (-1: none)
    std::vector<PingBudget> viewPingBudget_;   // per sender
};

// Writes the report as files into `dir` (created): desync-<tick>-p<player>/{world.bin, orders.bin,
// start.bin, info.txt}. Returns the folder, or "" on failure.
std::string writeDesyncReport(const DesyncReport& r, const std::string& dir);

}  // namespace d2k::net
