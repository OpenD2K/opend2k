#pragma once
// Connecting before the game (docs/multiplayer.md "Phase B: connection"): the host waits for its
// human slots to fill, the joiner says HELLO until it gets a START. Both checks happen here: the
// protocol version and the rules fingerprint (bin/ files) must match, else a readable REJECT.
// Pure: a Transport and the caller's clock. Phase C's lobby replaces the fixed slot filling.

#include "game/lockstep.hpp"
#include "net/net_session.hpp"
#include "net/transport.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace d2k::net {

class HostWait {
public:
    // `start`: the full game start; players[0] = the host, the other human players are the slots
    // (filled in join order; their names are replaced by the joiners'). `rulesHash`: this
    // machine's bin/ fingerprint (start.dataHash also covers the map).
    HostWait(Transport& t, game::MpStart start, std::uint64_t rulesHash);
    void poll(std::uint64_t nowMs);
    bool ready() const { return started_; }  // every slot filled, START sent
    int joined() const;                      // humans present incl. the host
    int needed() const { return start_.humanCount(); }
    const std::vector<std::string>& log() const { return log_; }  // one line per event (for the UI)
    // After ready(): the NetSession configuration (links with their START datagrams).
    NetConfig config() const;
    const game::MpStart& start() const { return start_; }

private:
    Transport& t_;
    game::MpStart start_;
    std::uint64_t rulesHash_;
    struct Slot {
        int peer = -1;
        std::vector<std::uint8_t> startMsg;
    };
    std::vector<Slot> slots_;  // per player (index 0 = host, unused)
    bool started_ = false;
    std::vector<std::string> log_;
};

class JoinWait {
public:
    enum class State { Connecting, Waiting, Started, Rejected, TimedOut };
    JoinWait(Transport& t, int hostPeer, std::string name, std::uint64_t rulesHash, std::uint64_t nowMs,
             std::uint32_t timeoutMs = 30000);
    void poll(std::uint64_t nowMs);
    State state() const { return state_; }
    const std::string& error() const { return error_; }
    int joined() const { return joined_; }
    int needed() const { return needed_; }
    // After Started: the game start and this computer's player.
    const game::MpStart& start() const { return start_; }
    int player() const { return player_; }
    NetConfig config() const;
    // The game could not start here (e.g. the map differs): tell the host (sent a few times).
    void abort(const std::string& reason);

private:
    Transport& t_;
    int host_;
    std::string name_;
    std::uint64_t rulesHash_;
    std::uint64_t begin_, lastHello_ = 0;
    std::uint32_t timeout_;
    State state_ = State::Connecting;
    std::string error_;
    int joined_ = 0, needed_ = 0, player_ = -1;
    game::MpStart start_;
};

}  // namespace d2k::net
