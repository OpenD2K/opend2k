#pragma once
// Split screen (docs/split-screen.md section 9): the two NetSessions of one process, on one clock. The caller closes,
// exchanges and runs every tick on both Worlds, so an order given in a frame runs in the next tick.

#include "net/net_session.hpp"

#include <cstdint>

namespace d2k::net {

// Player `player`'s side of the pair (0 or 1); the other one is on transport node `otherNode`.
NetConfig localPairConfig(const game::MpStart& start, int player, int otherNode, std::uint32_t ticksPerSecond);

// Everything either peer has to say, once in each direction: a.flush, b.poll, b.flush, a.poll. In this order each
// peer knows what the other has before it sends again, so a datagram never repeats a batch.
void pumpLocalPair(NetSession& a, NetSession& b, std::uint64_t nowMs);

// Closes the next tick on both and exchanges it. True when both can run it (false: ended or desync).
bool exchangeLocalPair(NetSession& a, NetSession& b, game::World& wa, game::World& wb, std::uint64_t nowMs);

}  // namespace d2k::net
