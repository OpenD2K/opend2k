#pragma once
// A small non-blocking IPv4 UDP socket (BSD sockets on macOS / Linux / Android / iOS, Winsock on
// Windows), shared by the rendezvous server (server/src) and the game's internet transport
// (src/net/internet_transport.*). No SDL, no game code.

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace opend2k {

// An IPv4 address + port, both in host byte order.
struct Endpoint {
    std::uint32_t ip = 0;
    std::uint16_t port = 0;
    bool valid() const { return ip != 0 && port != 0; }
    bool operator==(const Endpoint& o) const { return ip == o.ip && port == o.port; }
    bool operator!=(const Endpoint& o) const { return !(*this == o); }
    bool operator<(const Endpoint& o) const { return ip != o.ip ? ip < o.ip : port < o.port; }
    std::string str() const;      // "1.2.3.4:5"
    std::string ipStr() const;    // "1.2.3.4"
    std::uint64_t key() const { return (std::uint64_t(ip) << 16) | port; }
};

// "host", "host:port", "1.2.3.4:5" -> Endpoint (DNS names are resolved, IPv4 only). False + `error`.
bool resolveEndpoint(const std::string& hostPort, std::uint16_t defaultPort, Endpoint& out, std::string& error);
// Only parses "host[:port]" (no lookup). False on a bad port or an empty host.
bool splitHostPort(const std::string& in, std::string& host, std::uint16_t& port, std::uint16_t defaultPort);
// This machine's IPv4 addresses that are not loopback (the LAN candidates of a NAT punch).
std::vector<std::uint32_t> localIPv4Addresses();

class UdpSocket {
public:
    UdpSocket();
    ~UdpSocket();
    UdpSocket(const UdpSocket&) = delete;
    UdpSocket& operator=(const UdpSocket&) = delete;

    // Binds to `port` (0 = any free port) on `bindIp` (0 = every interface). False + `error`.
    bool open(std::uint16_t port, std::string& error, std::uint32_t bindIp = 0);
    bool isOpen() const;
    void close();
    std::uint16_t localPort() const;
    // Best effort (errors are losses, as for any datagram).
    void sendTo(const Endpoint& to, std::span<const std::uint8_t> data);
    // Non-blocking: false when nothing is waiting.
    bool receiveFrom(Endpoint& from, std::vector<std::uint8_t>& data);
    // Blocks up to `ms` milliseconds until a datagram is waiting (true) or the time is up (false).
    bool waitReadable(int ms);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace opend2k
