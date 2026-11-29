#pragma once
// The OpenD2K rendezvous protocol (docs/online-play.md): what the game and the online server
// (opend2k-server) say to each other over UDP, plus the NAT punch probes the players send to each
// other. Shared by server/src (the server) and src/net/internet_transport.* (the game).
//
// Every datagram starts with the magic "D2KR" (the game's own lockstep datagrams start with "D2KN",
// so one socket carries both), a type byte and the protocol version byte. Little-endian.
//
//   game -> server: HostRegister (create / refresh a room; also the host's keepalive), Join (join /
//                   refresh membership; also a joiner's keepalive), Leave, List (public rooms),
//                   RelaySend (a game datagram for another member of the room), Status
//   server -> game: RoomState (to the host: room code, members with their addresses), JoinState
//                   (to a joiner: ok / why not, the host's and the other joiners' addresses), ListReply,
//                   RelayData, StatusReply
//   game <-> game:  Punch (probe / ack, carries the room's nonce so strangers cannot fake it)
//
// Every request is idempotent and resent on a timer; the server answers with full states, so a
// lost datagram never matters (the same style as the game's lobby protocol).

#include "udp_socket.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace opend2k {

inline constexpr std::uint32_t kRendezvousMagic = 0x524B3244;  // "D2KR"
inline constexpr std::uint8_t kRendezvousVersion = 1;
inline constexpr std::uint16_t kDefaultServerPort = 47200;
inline constexpr std::size_t kRoomCodeLength = 6;
inline constexpr int kMaxLocalCandidates = 4;
inline constexpr std::size_t kMaxNameLength = 40;  // room name, map title, version strings

enum class RvType : std::uint8_t {
    HostRegister = 1,
    RoomState = 2,
    Join = 3,
    JoinState = 4,
    Leave = 5,
    List = 6,
    ListReply = 7,
    RelaySend = 8,
    RelayData = 9,
    Punch = 10,
    Status = 11,
    StatusReply = 12,
};

// Why a join (or a registration) failed. Sent as a byte; the text is made by the receiver.
enum class RvError : std::uint8_t {
    Ok = 0,
    NoSuchRoom = 1,
    WrongPassword = 2,
    RoomFull = 3,
    AlreadyStarted = 4,
    VersionMismatch = 5,
    RateLimited = 6,
    ServerFull = 7,
    TooManyFromAddress = 8,
    BadRequest = 9,
};
const char* rvErrorText(RvError e);

struct DecodeError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Room flags.
inline constexpr std::uint8_t kRoomPublic = 1;    // listed
inline constexpr std::uint8_t kRoomPassword = 2;  // a password is needed (joiners send its hash)
inline constexpr std::uint8_t kRoomOpen = 4;      // still in the lobby (a started game takes no joiners and is not listed)

struct HostRegisterMsg {
    std::uint64_t key = 0;          // the client's random session key (every later message carries it)
    std::uint32_t gameProtocol = 0; // the game's net protocol (joiners must have the same)
    std::uint8_t flags = kRoomPublic | kRoomOpen;
    std::uint64_t passwordHash = 0; // 0 = no password
    std::uint8_t mode = 0, players = 1, maxPlayers = 2;
    std::string name, map, version;
    std::vector<Endpoint> local;    // the host's LAN addresses + its socket port (same-network punch)
    // Optional tail (added with the stats table; the protocol version is unchanged: old servers ignore the extra bytes,
    // old clients just do not send it): the houses of the human players (0 Atreides, 1 Harkonnen, 2 Ordos), for the
    // server's aggregate house counters. Never names or addresses.
    std::vector<std::uint8_t> houses;
};
inline constexpr std::size_t kMaxHouses = 8;

struct MemberInfo {
    std::uint8_t id = 0;            // 0 = the host; joiners 1, 2, ... in join order (never reused in a room)
    Endpoint pub;                   // as the server sees it
    std::vector<Endpoint> local;
};

struct RoomStateMsg {
    RvError error = RvError::Ok;    // registration refused (rate limit, server full)
    std::string region;             // the server's region ("EU"; "" = none): room codes are shown as "EU-K7QZ3M"
    std::string code;
    std::uint64_t nonce = 0;        // the room's punch secret
    Endpoint you;                   // the host's public address as the server sees it
    std::vector<MemberInfo> members;  // the joiners (not the host)
};

struct JoinMsg {
    std::uint64_t key = 0;
    std::uint32_t gameProtocol = 0;
    std::string code;
    std::uint64_t passwordHash = 0;
    std::vector<Endpoint> local;
};

struct JoinStateMsg {
    RvError error = RvError::Ok;
    std::string region;
    std::string code;
    std::uint8_t you = 0;           // member id
    std::uint64_t nonce = 0;
    Endpoint yourPublic;
    MemberInfo host;                // id 0 (after the host left a started game: its last known addresses)
    std::vector<MemberInfo> peers;  // the other joiners, so every member can reach every member (the mesh)
};

struct LeaveMsg {
    std::uint64_t key = 0;
};

struct ListMsg {
    std::uint32_t gameProtocol = 0;  // informational (the reply lists every version, the game greys out others)
    std::uint16_t offset = 0;
};

struct RoomListing {
    std::string code, name, map, version;
    std::uint8_t mode = 0, players = 0, maxPlayers = 0, flags = 0;
    std::uint32_t gameProtocol = 0;
};

struct ListReplyMsg {
    std::string region;
    std::uint16_t total = 0, offset = 0;
    std::vector<RoomListing> rooms;
};

struct RelaySendHeader {
    std::uint64_t key = 0;
    std::uint8_t to = 0;
};

struct PunchMsg {
    std::uint64_t nonce = 0;
    std::uint8_t from = 0, to = 0;
    bool ack = false;
    std::uint32_t stamp = 0;  // the prober's clock (ms), echoed in the ack: the round-trip time
};

std::optional<RvType> rvType(std::span<const std::uint8_t> d);  // nullopt: not a rendezvous datagram

std::vector<std::uint8_t> encode(const HostRegisterMsg& m);
std::vector<std::uint8_t> encode(const RoomStateMsg& m);
std::vector<std::uint8_t> encode(const JoinMsg& m);
std::vector<std::uint8_t> encode(const JoinStateMsg& m);
std::vector<std::uint8_t> encode(const LeaveMsg& m);
std::vector<std::uint8_t> encode(const ListMsg& m);
std::vector<std::uint8_t> encode(const ListReplyMsg& m);
std::vector<std::uint8_t> encode(const PunchMsg& m);
std::vector<std::uint8_t> encodeRelaySend(std::uint64_t key, std::uint8_t to, std::span<const std::uint8_t> payload);
std::vector<std::uint8_t> encodeRelayData(std::uint8_t from, std::span<const std::uint8_t> payload);
std::vector<std::uint8_t> encodeStatusQuery();
std::vector<std::uint8_t> encodeStatusReply(const std::string& text);

// Decoders throw DecodeError on malformed data.
HostRegisterMsg decodeHostRegister(std::span<const std::uint8_t> d);
RoomStateMsg decodeRoomState(std::span<const std::uint8_t> d);
JoinMsg decodeJoin(std::span<const std::uint8_t> d);
JoinStateMsg decodeJoinState(std::span<const std::uint8_t> d);
LeaveMsg decodeLeave(std::span<const std::uint8_t> d);
ListMsg decodeList(std::span<const std::uint8_t> d);
ListReplyMsg decodeListReply(std::span<const std::uint8_t> d);
PunchMsg decodePunch(std::span<const std::uint8_t> d);
// RelaySend: the header + where the payload starts. RelayData: the sender + the payload.
RelaySendHeader decodeRelaySend(std::span<const std::uint8_t> d, std::size_t& payloadOffset);
std::uint8_t decodeRelayData(std::span<const std::uint8_t> d, std::size_t& payloadOffset);
std::string decodeStatusReply(std::span<const std::uint8_t> d);

// Bytes in front of a relayed payload (for size limits).
inline constexpr std::size_t kRelaySendOverhead = 4 + 1 + 1 + 8 + 1;
inline constexpr std::size_t kRelayDataOverhead = 4 + 1 + 1 + 1;

// --- room codes, passwords, invite links -----------------------------------------------------

// Regions: every server has a short region id (config "region", 1-8 of A-Z / 0-9, e.g. "EU"). Players see
// room codes with it in front ("EU-K7QZ3M") so a code or link says which server holds the room; the
// server itself stores and matches the 6 letters only. "" = a server without a region.
inline constexpr std::size_t kMaxRegionLength = 8;
// "eu", " EU " -> "EU"; "" when not a valid region id.
std::string normalizeRegion(const std::string& text);

// The letters of a room code: A-Z without I and O (no confusion with 1 / 0).
inline constexpr char kRoomCodeAlphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ";
// A code from 64 random bits (6 letters, 24^6 = 191 million codes).
std::string makeRoomCode(std::uint64_t random);
// "abc-def", " ABC DEF " -> "ABCDEF"; "" when it is not a valid code (6 letters, no region).
std::string normalizeRoomCode(const std::string& text);
// A typed code with or without its region: "eu-k7q-z3m" -> region "EU", code "K7QZ3M"; "K7QZ3M" -> region "".
// False when the last 6 characters are not a code or the rest is not a region id.
bool parseRoomCode(const std::string& text, std::string& region, std::string& code);
// "EU" + "K7QZ3M" -> "EU-K7QZ3M" ("" region: the code alone).
std::string displayRoomCode(const std::string& region, const std::string& code);
// The password as sent: a salted 64-bit hash (0 = no password). The server never sees the text.
// (A casual lock for a game room, not a secret: the traffic is not encrypted.)
std::uint64_t passwordHash(const std::string& password);

// Invite links: "opend2k://join/EU-ABCDEF" (the region picks the server from the game's region list) or, for a
// server not in that list, "opend2k://join/EU-ABCDEF?server=host:port". https://.../join/... links (a web page
// later) are understood the same way. `code` = the displayed code (with its region).
std::string makeInviteLink(const std::string& code, const std::string& server = std::string());
// A pasted link or a typed code -> region ("" = none given), code (6 letters) and server (when the link names
// one). False: neither a link nor a code.
bool parseInvite(const std::string& text, std::string& region, std::string& code, std::string& server);

}  // namespace opend2k
