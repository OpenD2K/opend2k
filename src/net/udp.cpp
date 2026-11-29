// UDP transport (net/udp.hpp). The only file in src/net with OS calls.

#include "net/udp.hpp"

#include <cstring>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <mstcpip.h>
#ifndef SIO_UDP_CONNRESET
#define SIO_UDP_CONNRESET _WSAIOW(IOC_VENDOR, 12)
#endif
using SocketHandle = SOCKET;
static constexpr SocketHandle kNoSocket = INVALID_SOCKET;
static int lastError() { return WSAGetLastError(); }
static bool wouldBlock(int e) { return e == WSAEWOULDBLOCK; }
static void closeSocket(SocketHandle s) { closesocket(s); }
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
using SocketHandle = int;
static constexpr SocketHandle kNoSocket = -1;
static int lastError() { return errno; }
static bool wouldBlock(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR; }
static void closeSocket(SocketHandle s) { close(s); }
#endif

namespace d2k::net {

namespace {

#ifdef _WIN32
// WSAStartup once per process (kept: the process exits soon after the last socket anyway).
bool startNetworking() {
    static const bool ok = [] {
        WSADATA d;
        return WSAStartup(MAKEWORD(2, 2), &d) == 0;
    }();
    return ok;
}
#else
bool startNetworking() { return true; }
#endif

std::string errorText(int e) {
#ifdef _WIN32
    return "socket error " + std::to_string(e);
#else
    return std::strerror(e);
#endif
}

bool sameAddr(const sockaddr_in& a, const sockaddr_in& b) {
    return a.sin_addr.s_addr == b.sin_addr.s_addr && a.sin_port == b.sin_port;
}

}  // namespace

bool splitHostPort(const std::string& in, std::string& host, std::uint16_t& port, std::uint16_t defaultPort) {
    host = in;
    port = defaultPort;
    const auto colon = in.rfind(':');
    if (colon == std::string::npos) return !host.empty();
    host = in.substr(0, colon);
    const std::string p = in.substr(colon + 1);
    if (p.empty() || p.size() > 5) return false;
    unsigned v = 0;
    for (char c : p) {
        if (c < '0' || c > '9') return false;
        v = v * 10 + unsigned(c - '0');
    }
    if (v == 0 || v > 65535) return false;
    port = static_cast<std::uint16_t>(v);
    return !host.empty();
}

struct UdpTransport::Impl {
    SocketHandle sock = kNoSocket;
    std::vector<sockaddr_in> peers;
    std::vector<std::uint8_t> buf = std::vector<std::uint8_t>(kMaxDatagram + 1);
};

UdpTransport::UdpTransport() : impl_(std::make_unique<Impl>()) {}

UdpTransport::~UdpTransport() {
    if (impl_->sock != kNoSocket) closeSocket(impl_->sock);
}

bool UdpTransport::open(std::uint16_t port, std::string& error) {
    if (!startNetworking()) {
        error = "network start-up failed (WSAStartup)";
        return false;
    }
    SocketHandle s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNoSocket) {
        error = "cannot create a UDP socket: " + errorText(lastError());
        return false;
    }
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {
        error = "cannot use UDP port " + std::to_string(port) + ": " + errorText(lastError());
        closeSocket(s);
        return false;
    }
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    // A datagram to a closed port makes Windows fail the NEXT recvfrom with WSAECONNRESET; off.
    BOOL no = FALSE;
    DWORD ret = 0;
    WSAIoctl(s, SIO_UDP_CONNRESET, &no, sizeof no, nullptr, 0, &ret, nullptr, nullptr);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int big = 1 << 20;  // room for bursts (a slow frame must not drop the peers' batches)
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&big), sizeof big);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&big), sizeof big);
    impl_->sock = s;
    return true;
}

std::uint16_t UdpTransport::localPort() const {
    if (impl_->sock == kNoSocket) return 0;
    sockaddr_in a{};
    socklen_t n = sizeof a;
    if (getsockname(impl_->sock, reinterpret_cast<sockaddr*>(&a), &n) != 0) return 0;
    return ntohs(a.sin_port);
}

int UdpTransport::addPeer(const std::string& host, std::uint16_t port, std::string& error) {
    if (!startNetworking()) {
        error = "network start-up failed";
        return -1;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        error = "cannot find the address of \"" + host + "\"";
        return -1;
    }
    sockaddr_in a{};
    std::memcpy(&a, res->ai_addr, sizeof a);
    freeaddrinfo(res);
    a.sin_port = htons(port);
    for (std::size_t i = 0; i < impl_->peers.size(); ++i)
        if (sameAddr(impl_->peers[i], a)) return static_cast<int>(i);
    impl_->peers.push_back(a);
    return static_cast<int>(impl_->peers.size()) - 1;
}

void UdpTransport::send(int peer, std::span<const std::uint8_t> datagram) {
    if (impl_->sock == kNoSocket || peer < 0 || peer >= static_cast<int>(impl_->peers.size()) || datagram.size() > kMaxDatagram) return;
    const sockaddr_in& a = impl_->peers[static_cast<std::size_t>(peer)];
    sendto(impl_->sock, reinterpret_cast<const char*>(datagram.data()), static_cast<int>(datagram.size()), 0,
           reinterpret_cast<const sockaddr*>(&a), sizeof a);  // (best effort: errors are losses)
}

bool UdpTransport::receive(int& peer, std::vector<std::uint8_t>& datagram) {
    if (impl_->sock == kNoSocket) return false;
    for (;;) {
        sockaddr_in from{};
        socklen_t n = sizeof from;
        const auto got = recvfrom(impl_->sock, reinterpret_cast<char*>(impl_->buf.data()), static_cast<int>(impl_->buf.size()), 0,
                                  reinterpret_cast<sockaddr*>(&from), &n);
        if (got < 0) {
            const int e = lastError();
            if (wouldBlock(e)) return false;
#ifdef _WIN32
            if (e == WSAECONNRESET || e == WSAEMSGSIZE) continue;
#else
            if (e == ECONNREFUSED) continue;
#endif
            return false;
        }
        int id = -1;
        for (std::size_t i = 0; i < impl_->peers.size(); ++i)
            if (sameAddr(impl_->peers[i], from)) id = static_cast<int>(i);
        if (id < 0) {
            if (!accept_) continue;
            impl_->peers.push_back(from);
            id = static_cast<int>(impl_->peers.size()) - 1;
        }
        peer = id;
        datagram.assign(impl_->buf.begin(), impl_->buf.begin() + got);
        return true;
    }
}

std::string UdpTransport::peerName(int peer) const {
    if (peer < 0 || peer >= static_cast<int>(impl_->peers.size())) return {};
    const sockaddr_in& a = impl_->peers[static_cast<std::size_t>(peer)];
    char ip[INET_ADDRSTRLEN] = {};
    inet_ntop(AF_INET, &a.sin_addr, ip, sizeof ip);
    return std::string(ip) + ":" + std::to_string(ntohs(a.sin_port));
}

std::vector<std::string> localAddresses() {
    std::vector<std::string> out;
#ifdef _WIN32
    if (!startNetworking()) return out;
    ULONG size = 16384;
    std::vector<std::uint8_t> buf(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, list, &size) ==
        ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, nullptr, list, &size) !=
            NO_ERROR)
            return out;
    }
    for (auto* a = list; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* sa = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            char ip[INET_ADDRSTRLEN] = {};
            inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip);
            out.emplace_back(ip);
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return out;
    for (ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
        const auto* sa = reinterpret_cast<const sockaddr_in*>(a->ifa_addr);
        if ((ntohl(sa->sin_addr.s_addr) >> 24) == 127) continue;
        char ip[INET_ADDRSTRLEN] = {};
        inet_ntop(AF_INET, &sa->sin_addr, ip, sizeof ip);
        out.emplace_back(ip);
    }
    freeifaddrs(list);
#endif
    return out;
}

}  // namespace d2k::net
