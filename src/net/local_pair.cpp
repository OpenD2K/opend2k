// Two lockstep peers of one process (net/local_pair.hpp).

#include "net/local_pair.hpp"

namespace d2k::net {

NetConfig localPairConfig(const game::MpStart& start, int player, int otherNode, std::uint32_t ticksPerSecond) {
    NetConfig cfg;
    cfg.start = start;
    cfg.localPlayer = player;
    cfg.host = player == 0;
    cfg.links = {{otherNode, 1 - player, {}}};
    cfg.ticksPerSecond = ticksPerSecond;
    cfg.sameProcess = true;
    return cfg;
}

void pumpLocalPair(NetSession& a, NetSession& b, std::uint64_t nowMs) {
    a.flush(nowMs);
    b.poll(nowMs);
    b.flush(nowMs);
    a.poll(nowMs);
}

bool exchangeLocalPair(NetSession& a, NetSession& b, game::World& wa, game::World& wb, std::uint64_t nowMs) {
    a.closeTick(wa);
    b.closeTick(wb);
    for (int i = 0; i < 4; ++i) {
        pumpLocalPair(a, b, nowMs);
        if (a.canTick(wa) && b.canTick(wb)) return true;
    }
    return false;
}

}  // namespace d2k::net
