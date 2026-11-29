// Non-blocking IPv4 UDP socket (server/common/udp_socket.hpp). The only OS calls of the server.

#include "udp_socket.hpp"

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
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
using SocketHandle = int;
static constexpr SocketHandle kNoSocket = -1;
static int lastError() { return errno; }
static bool wouldBlock(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR; }
static void closeSocket(SocketHandle s) { ::close(s); }
#endif

namespace opend2k {

namespace {

#ifdef _WIN32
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

sockaddr_in toSockaddr(const Endpoint& e) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(e.ip);
    a.sin_port = htons(e.port);
    return a;
}

}  // namespace

std::string Endpoint::ipStr() const {
    return std::to_string((ip >> 24) & 255) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) + "." +
           std::to_string(ip & 255);
}

std::string Endpoint::str() const { return ipStr() + ":" + std::to_string(port); }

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

bool resolveEndpoint(const std::string& hostPort, std::uint16_t defaultPort, Endpoint& out, std::string& error) {
    std::string host;
    std::uint16_t port = 0;
    if (!splitHostPort(hostPort, host, port, defaultPort)) {
        error = "bad address \"" + hostPort + "\" (HOST or HOST:PORT)";
        return false;
    }
    if (!startNetworking()) {
        error = "network start-up failed";
        return false;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        error = "cannot find the address of \"" + host + "\"";
        return false;
    }
    sockaddr_in a{};
    std::memcpy(&a, res->ai_addr, sizeof a);
    freeaddrinfo(res);
    out.ip = ntohl(a.sin_addr.s_addr);
    out.port = port;
    return true;
}

std::vector<std::uint32_t> localIPv4Addresses() {
    std::vector<std::uint32_t> out;
#ifdef _WIN32
    if (!startNetworking()) return out;
    ULONG size = 16384;
    std::vector<std::uint8_t> buf(size);
    auto* list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    if (r == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        list = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
        r = GetAdaptersAddresses(AF_INET, flags, nullptr, list, &size);
    }
    if (r != NO_ERROR) return out;
    for (auto* a = list; a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) {
            const auto* sa = reinterpret_cast<const sockaddr_in*>(u->Address.lpSockaddr);
            out.push_back(ntohl(sa->sin_addr.s_addr));
        }
    }
#else
    ifaddrs* list = nullptr;
    if (getifaddrs(&list) != 0) return out;
    for (ifaddrs* a = list; a; a = a->ifa_next) {
        if (!a->ifa_addr || a->ifa_addr->sa_family != AF_INET) continue;
        const auto* sa = reinterpret_cast<const sockaddr_in*>(a->ifa_addr);
        const std::uint32_t ip = ntohl(sa->sin_addr.s_addr);
        if ((ip >> 24) == 127 || (ip >> 16) == 0xA9FE) continue;  // loopback, link-local
        out.push_back(ip);
    }
    freeifaddrs(list);
#endif
    return out;
}

struct UdpSocket::Impl {
    SocketHandle sock = kNoSocket;
    std::vector<std::uint8_t> buf = std::vector<std::uint8_t>(65536);
};

UdpSocket::UdpSocket() : impl_(std::make_unique<Impl>()) {}
UdpSocket::~UdpSocket() { close(); }

bool UdpSocket::isOpen() const { return impl_->sock != kNoSocket; }

void UdpSocket::close() {
    if (impl_->sock != kNoSocket) closeSocket(impl_->sock);
    impl_->sock = kNoSocket;
}

bool UdpSocket::open(std::uint16_t port, std::string& error, std::uint32_t bindIp) {
    close();
    if (!startNetworking()) {
        error = "network start-up failed (WSAStartup)";
        return false;
    }
    SocketHandle s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == kNoSocket) {
        error = "cannot create a UDP socket: " + errorText(lastError());
        return false;
    }
    const sockaddr_in a = toSockaddr(Endpoint{bindIp, port});
    if (bind(s, reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) {
        error = "cannot use UDP port " + std::to_string(port) + ": " + errorText(lastError());
        closeSocket(s);
        return false;
    }
#ifdef _WIN32
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
    BOOL no = FALSE;  // a datagram to a closed port must not fail the next recvfrom (WSAECONNRESET)
    DWORD ret = 0;
    WSAIoctl(s, SIO_UDP_CONNRESET, &no, sizeof no, nullptr, 0, &ret, nullptr, nullptr);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    int big = 1 << 20;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char*>(&big), sizeof big);
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char*>(&big), sizeof big);
    impl_->sock = s;
    return true;
}

std::uint16_t UdpSocket::localPort() const {
    if (impl_->sock == kNoSocket) return 0;
    sockaddr_in a{};
    socklen_t n = sizeof a;
    if (getsockname(impl_->sock, reinterpret_cast<sockaddr*>(&a), &n) != 0) return 0;
    return ntohs(a.sin_port);
}

void UdpSocket::sendTo(const Endpoint& to, std::span<const std::uint8_t> data) {
    if (impl_->sock == kNoSocket || !to.valid() || data.size() > 65507) return;
    const sockaddr_in a = toSockaddr(to);
    sendto(impl_->sock, reinterpret_cast<const char*>(data.data()), static_cast<int>(data.size()), 0, reinterpret_cast<const sockaddr*>(&a),
           sizeof a);
}

bool UdpSocket::receiveFrom(Endpoint& from, std::vector<std::uint8_t>& data) {
    if (impl_->sock == kNoSocket) return false;
    for (;;) {
        sockaddr_in a{};
        socklen_t n = sizeof a;
        const auto got = recvfrom(impl_->sock, reinterpret_cast<char*>(impl_->buf.data()), static_cast<int>(impl_->buf.size()), 0,
                                  reinterpret_cast<sockaddr*>(&a), &n);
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
        from.ip = ntohl(a.sin_addr.s_addr);
        from.port = ntohs(a.sin_port);
        data.assign(impl_->buf.begin(), impl_->buf.begin() + got);
        return true;
    }
}

bool UdpSocket::waitReadable(int ms) {
    if (impl_->sock == kNoSocket) return false;
    fd_set set;
    FD_ZERO(&set);
    FD_SET(impl_->sock, &set);
    timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
#ifdef _WIN32
    return select(0, &set, nullptr, nullptr, &tv) > 0;
#else
    return select(impl_->sock + 1, &set, nullptr, nullptr, &tv) > 0;
#endif
}

}  // namespace opend2k
