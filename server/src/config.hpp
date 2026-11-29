#pragma once
// opend2k-server settings (server/deploy/opend2k-server.conf): "key = value" lines, '#' comments.

#include <cstdint>
#include <string>
#include <vector>

namespace opend2k {

struct ServerConfig {
    std::uint16_t port = 47200;          // UDP port (rendezvous, punch help, relay and status: one port)
    std::string bind = "0.0.0.0";        // address to bind
    std::string region;                  // this server's region id ("US", "EU", "AS"; 1-8 of A-Z 0-9): room codes read "EU-K7QZ3M"
    int maxRooms = 2000;                 // rooms on the whole server
    int maxRoomSize = 8;                 // players in one room (host included)
    int maxRoomsPerIp = 3;               // rooms hosted from one IP address
    int maxClientsPerIp = 16;            // hosts + joiners from one IP address (a LAN party behind one NAT)
    // Silence limits (seconds). Long enough for a slow device loading the game (no keepalives meanwhile).
    int roomIdleTimeoutS = 60;           // a room closes when its host is silent this long
    int memberTimeoutS = 60;             // a joiner leaves when silent this long
    int roomMaxAgeH = 12;                // hard limit on a room's life
    // Relay limits per link (member -> one other member; a host with 3 clients gets 3x). A game at
    // GameSpeed 100 sends up to 60 datagrams/s per link, ~1-5 KB/s.
    int relayKBps = 48;                  // relay bandwidth per link (KB/s)
    int relayBurstKB = 96;               // bucket size per link
    int relayPacketsPerS = 120;          // relay packets per link per second
    int relayMaxPacket = 16384;          // largest relayed datagram (bytes)
    int relayTotalKBps = 0;              // the whole server's relay budget (0 = unlimited)
    int controlPerS = 20;                // other requests per IP per second (lists, keepalives, ...)
    int controlBurst = 60;
    int joinAttemptsPerMin = 20;         // new joins / failed joins per IP per minute (room-code guessing)
    std::string statsFile;               // aggregate game statistics, JSON ("" = kept in memory only; restarts reset them)
    bool logIps = false;                 // IP addresses in the log (default: never written)
    bool verbose = false;                // one line per room event
    int simulateLatencyMs = 0;           // tests only: hold every answer this long (a far-away region on localhost)
};

// Reads `path` over the defaults. False + `error` (line number) on a bad line or an unreadable file.
bool loadConfig(const std::string& path, ServerConfig& c, std::string& error);
// Applies one "key=value" (also used for command-line overrides). False on an unknown key / bad value.
bool applyConfigValue(ServerConfig& c, const std::string& key, const std::string& value, std::string& error);
std::string configSummary(const ServerConfig& c);

}  // namespace opend2k
