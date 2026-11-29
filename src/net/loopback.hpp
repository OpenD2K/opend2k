#pragma once
// An in-process network for tests: several LoopbackTransport endpoints on one LoopbackNetwork,
// with simulated loss, duplication, latency (and so reordering), driven by a clock the test sets.
// Deterministic (its own RNG), no sockets. Peer ids are the endpoints' node numbers.

#include "net/transport.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace d2k::net {

struct LinkConditions {
    double loss = 0;        // probability a datagram is dropped
    double duplicate = 0;   // probability a datagram arrives twice
    std::uint32_t minLatencyMs = 0, maxLatencyMs = 0;  // uniform per datagram (different = reordering)
};

class LoopbackNetwork {
public:
    explicit LoopbackNetwork(std::uint32_t seed = 1) : rng_(seed) {}
    void setConditions(const LinkConditions& c) { cond_ = c; }
    void setTime(std::uint64_t ms) { now_ = ms; }
    std::uint64_t time() const { return now_; }
    int addNode();  // returns its id
    std::uint64_t sent() const { return sent_; }
    std::uint64_t dropped() const { return dropped_; }

private:
    friend class LoopbackTransport;
    struct Packet {
        std::uint64_t due;
        std::uint64_t order;  // tie-break: FIFO among equal due times
        int from;
        std::vector<std::uint8_t> data;
    };
    void post(int from, int to, std::span<const std::uint8_t> data);
    bool take(int node, int& from, std::vector<std::uint8_t>& data);
    std::uint32_t rand();
    double rand01() { return (rand() & 0xFFFFFF) / double(0x1000000); }

    LinkConditions cond_;
    std::uint64_t now_ = 0, counter_ = 0, sent_ = 0, dropped_ = 0;
    std::uint32_t rng_;
    std::vector<std::vector<Packet>> inbox_;  // per node, unsorted
};

// The mesh resolver of a loopback game (LobbyClient::setPeerResolver): "loopback#N" -> node N (else -1).
inline int loopbackPeer(const std::string& name) {
    const std::string prefix = "loopback#";
    if (name.rfind(prefix, 0) != 0) return -1;
    try {
        return std::stoi(name.substr(prefix.size()));
    } catch (...) {
        return -1;
    }
}

class LoopbackTransport final : public Transport {
public:
    LoopbackTransport(LoopbackNetwork& net) : net_(net), node_(net.addNode()) {}
    int node() const { return node_; }
    void send(int peer, std::span<const std::uint8_t> datagram) override { net_.post(node_, peer, datagram); }
    bool receive(int& peer, std::vector<std::uint8_t>& datagram) override { return net_.take(node_, peer, datagram); }
    std::string peerName(int peer) const override { return "loopback#" + std::to_string(peer); }

private:
    LoopbackNetwork& net_;
    int node_;
};

}  // namespace d2k::net
