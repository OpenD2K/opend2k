// LAN discovery sockets (net/discovery.hpp). Its own small socket code (IPv4 UDP, broadcast), so the
// game transport (net/udp.cpp) stays untouched.

#include "net/discovery.hpp"

#include "net/protocol.hpp"
#include "net/udp.hpp"

#include <algorithm>
#include <cstring>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using DSocket = SOCKET;
static const DSocket kNoDSocket = INVALID_SOCKET;
static void closeDSocket(DSocket s) { closesocket(s); }
static bool startDNetworking() {
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
}
static void setNonBlocking(DSocket s) {
    u_long on = 1;
    ioctlsocket(s, FIONBIO, &on);
}
using DSockLen = int;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
using DSocket = int;
static const DSocket kNoDSocket = -1;
static void closeDSocket(DSocket s) { close(s); }
static bool startDNetworking() { return true; }
static void setNonBlocking(DSocket s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
using DSockLen = socklen_t;
#endif

namespace d2k::net {

namespace {

DSocket openBroadcastSocket(std::uint16_t bindPort) {
    if (!startDNetworking()) return kNoDSocket;
    DSocket s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNoDSocket) return s;
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&on), sizeof on);
    if (bindPort) {
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&on), sizeof on);
#ifdef SO_REUSEPORT
        setsockopt(s, SOL_SOCKET, SO_REUSEPORT, reinterpret_cast<const char*>(&on), sizeof on);
#endif
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(bindPort);
    if (bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {
        if (!bindPort) {
            closeDSocket(s);
            return kNoDSocket;
        }
        // The discovery port is taken (another scanner without port sharing): any port still asks around.
        a.sin_port = 0;
        if (bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {
            closeDSocket(s);
            return kNoDSocket;
        }
    }
    setNonBlocking(s);
    return s;
}

void sendTo(DSocket s, std::uint32_t addrHost, std::uint16_t port, const std::vector<std::uint8_t>& d) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(addrHost);
    a.sin_port = htons(port);
    sendto(s, reinterpret_cast<const char*>(d.data()), static_cast<int>(d.size()), 0, reinterpret_cast<const sockaddr*>(&a), sizeof a);
}

}  // namespace

struct LanBeacon::Impl {
    DSocket s = kNoDSocket;
};

LanBeacon::LanBeacon() : impl_(std::make_unique<Impl>()) { impl_->s = openBroadcastSocket(0); }
LanBeacon::~LanBeacon() {
    if (impl_->s != kNoDSocket) closeDSocket(impl_->s);
}

void LanBeacon::tick(std::uint64_t now, const std::vector<std::uint8_t>& beacon) {
    if (impl_->s == kNoDSocket || (last_ != 0 && now - last_ < 2000)) return;
    last_ = now;
    sendTo(impl_->s, INADDR_BROADCAST, kDiscoveryPort, beacon);
    sendTo(impl_->s, INADDR_LOOPBACK, kDiscoveryPort, beacon);
}

struct LanScanner::Impl {
    DSocket s = kNoDSocket;
};

LanScanner::LanScanner() : impl_(std::make_unique<Impl>()) { impl_->s = openBroadcastSocket(kDiscoveryPort); }
LanScanner::~LanScanner() {
    if (impl_->s != kNoDSocket) closeDSocket(impl_->s);
}
bool LanScanner::ok() const { return impl_->s != kNoDSocket; }

void LanScanner::poll(std::uint64_t now) {
    if (impl_->s == kNoDSocket) return;
    if (lastQuery_ == 0 || now - lastQuery_ >= 2000) {
        lastQuery_ = now;
        const auto q = encodeQuery();
        sendTo(impl_->s, INADDR_BROADCAST, kDefaultPort, q);
        sendTo(impl_->s, INADDR_LOOPBACK, kDefaultPort, q);
    }
    std::vector<std::uint8_t> buf(2048);
    for (int n = 0; n < 64; ++n) {
        sockaddr_in from{};
        DSockLen len = sizeof from;
        const auto got = recvfrom(impl_->s, reinterpret_cast<char*>(buf.data()), static_cast<int>(buf.size()), 0,
                                  reinterpret_cast<sockaddr*>(&from), &len);
        if (got <= 0) break;
        const std::span<const std::uint8_t> d(buf.data(), static_cast<std::size_t>(got));
        if (messageType(d) != MsgType::Beacon) continue;
        try {
            LanGame g = decodeBeacon(d);
            // A beacon answering our query comes from the game socket (its port); a broadcast one names it.
            if (g.port == 0) g.port = ntohs(from.sin_port);
            char ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip);
            g.address = std::string(ip) + ":" + std::to_string(g.port);
            auto it = std::find_if(games_.begin(), games_.end(), [&](const Found& f) { return f.game.address == g.address; });
            if (it == games_.end()) games_.push_back({std::move(g), now});
            else *it = {std::move(g), now};
        } catch (const game::SaveError&) {
        }
    }
    games_.erase(std::remove_if(games_.begin(), games_.end(), [&](const Found& f) { return now - f.heard > 6000; }), games_.end());
    // One game heard both on 127.0.0.1 and a LAN address: keep both (the player picks); sorted by address.
    std::sort(games_.begin(), games_.end(), [](const Found& a, const Found& b) { return a.game.address < b.game.address; });
}

}  // namespace d2k::net
