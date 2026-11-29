#pragma once
// Direct UDP transport over plain sockets (BSD sockets on macOS / Linux / Android / iOS, Winsock on
// Windows). IPv4. Non-blocking. Peers are addresses numbered in the order they were added (join:
// addPeer(host)) or first heard from (host: acceptNewPeers). No SDL.

#include "net/transport.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace d2k::net {

inline constexpr std::uint16_t kDefaultPort = 47100;

// "host", "host:port", "1.2.3.4:5" -> host + port (port = `defaultPort` when absent). False on a bad port.
bool splitHostPort(const std::string& in, std::string& host, std::uint16_t& port, std::uint16_t defaultPort = kDefaultPort);

class UdpTransport final : public Transport {
public:
    UdpTransport();
    ~UdpTransport() override;
    UdpTransport(const UdpTransport&) = delete;
    UdpTransport& operator=(const UdpTransport&) = delete;

    // Binds to `port` on every interface (0 = any free port). False + `error` on failure.
    bool open(std::uint16_t port, std::string& error);
    std::uint16_t localPort() const;
    // Resolves `host` (name or dotted IPv4) and returns its peer id, or -1 + `error`.
    int addPeer(const std::string& host, std::uint16_t port, std::string& error);
    // Host: datagrams from unknown addresses become new peers (else they are ignored).
    void acceptNewPeers(bool on) { accept_ = on; }

    void send(int peer, std::span<const std::uint8_t> datagram) override;
    bool receive(int& peer, std::vector<std::uint8_t>& datagram) override;
    std::string peerName(int peer) const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool accept_ = false;
};

// This machine's IPv4 addresses that are not loopback (for "tell the other player this address").
std::vector<std::string> localAddresses();

}  // namespace d2k::net
