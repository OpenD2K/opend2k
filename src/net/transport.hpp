#pragma once
// The datagram transport under the lockstep layer (docs/multiplayer.md "Phase B"). Unreliable,
// unordered datagrams to numbered peers - direct UDP (net/udp.hpp), an in-process loopback for tests
// (net/loopback.hpp), the internet transport (net/internet_transport.hpp: punch-through or the online server's
// relay): the lockstep layer never knows which. Reliability
// (redundant resends + acks) lives above it, in net/net_session.hpp. No SDL, no game logic.

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace d2k::net {

// Largest datagram any transport must carry (UDP over IPv4: 65507 payload bytes).
inline constexpr std::size_t kMaxDatagram = 65507;

class Transport {
public:
    virtual ~Transport() = default;
    // Best effort: a datagram may be lost, duplicated or reordered. Unknown peers are ignored.
    virtual void send(int peer, std::span<const std::uint8_t> datagram) = 0;
    // Non-blocking: false when nothing is waiting. `peer` = the sender's id; a transport that
    // accepts new peers (a host) gives a datagram from an unknown address a new id.
    virtual bool receive(int& peer, std::vector<std::uint8_t>& datagram) = 0;
    // For messages ("192.168.1.20:47100"); "" for unknown ids.
    virtual std::string peerName(int peer) const = 0;
    // The mesh (docs/multiplayer.md section 12): how the host names a peer's machine in the START mesh table, for
    // the joiners' LobbyClient::setPeerResolver. UDP / loopback: the peer's address (peerName); a transport whose
    // peers are not addresses (the internet transport's room members) names them its own way.
    virtual std::string meshAddress(int peer) const { return peerName(peer); }
    // Whether datagrams to this peer go through the online server's relay (slow, rate limited): the file transfer
    // (net/file_transfer.hpp) sends slower then. UDP / loopback: never.
    virtual bool relayed(int /*peer*/) const { return false; }
};

}  // namespace d2k::net
