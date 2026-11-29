#pragma once
// LAN discovery sockets (docs/multiplayer.md "Phase C"): a host announces its open lobby with a
// BEACON datagram broadcast to the discovery port every 2 s (LanBeacon); a joiner's LanScanner
// listens on that port and also asks around (a QUERY broadcast to the default game port, which an
// open lobby answers with a BEACON). Separate small sockets, so net/udp.cpp stays the game transport.
// IPv4 limited broadcast (255.255.255.255) plus 127.0.0.1 (two games on one machine). No SDL.

#include "net/lobby.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace d2k::net {

inline constexpr std::uint16_t kDiscoveryPort = 47101;

class LanBeacon {
public:
    LanBeacon();
    ~LanBeacon();
    LanBeacon(const LanBeacon&) = delete;
    LanBeacon& operator=(const LanBeacon&) = delete;
    // `beacon` = LobbyHost::beacon(port); sent every 2 s while called each frame.
    void tick(std::uint64_t nowMs, const std::vector<std::uint8_t>& beacon);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::uint64_t last_ = 0;
};

class LanScanner {
public:
    LanScanner();
    ~LanScanner();
    LanScanner(const LanScanner&) = delete;
    LanScanner& operator=(const LanScanner&) = delete;
    // Receives beacons; asks again every 2 s (and at once after refresh()). Games not heard for 6 s drop out.
    void poll(std::uint64_t nowMs);
    void refresh() { lastQuery_ = 0; }
    struct Found {
        LanGame game;
        std::uint64_t heard = 0;
    };
    const std::vector<Found>& games() const { return games_; }
    bool ok() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::uint64_t lastQuery_ = 0;
    std::vector<Found> games_;
};

}  // namespace d2k::net
