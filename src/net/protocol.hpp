#pragma once
// OpenD2K network messages (docs/multiplayer.md "Phase B: wire protocol"). Every datagram starts
// with the magic "D2KN" and a type byte. HELLO and REJECT keep their fixed prefix in every protocol
// version, so a peer with another version still gets a readable "version mismatch" answer.

#include "game/lockstep.hpp"
#include "net/map_ping.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace d2k::net {

// The network protocol: the lockstep packets + the game start / order encoding (kMpProtocol).
inline constexpr std::uint32_t kNetProtocol = 1000 + game::kMpProtocol;
inline constexpr std::uint32_t kNetMagic = 0x4E4B3244;  // "D2KN"

enum class MsgType : std::uint8_t {
    Hello = 1,    // join -> host: protocol, rules fingerprint, name (resent until answered)
    Welcome = 2,  // host -> join: your player slot, joined / needed (waiting for more players)
    Reject = 3,   // host -> join: why not (version, data, full, already started)
    Start = 4,    // host -> join: your player index + the MpStart (encodeStart)
    Tick = 5,     // lockstep: acks, order batches, sync hashes, leave / desync status, chat
    Abort = 6,    // join -> host: could not start the game (e.g. the map differs); the slot leaves
    // Phase C (net/lobby.hpp):
    LobbyState = 7,   // host -> join: the whole lobby (players, rules, chat), your row; on change + every 500 ms
    LobbyClient = 8,  // join -> host: my row (name, house, colour, team, start, ready) + my unacknowledged chat
    Query = 9,        // anyone -> host port (LAN broadcast): "who hosts a game here?"
    Beacon = 10,      // host -> LAN (broadcast) / the asker: an OpenD2K game is open here
    // In-lobby transfer of community content (net/file_transfer.hpp, kMpProtocol 7):
    XferRequest = 11,  // join -> host: send me the offer (stage 0) / these files (stage 1) of fingerprint F
    XferOffer = 12,    // host -> join: the offer's size, or why nothing can be sent
    XferChunk = 13,    // host -> join: one numbered piece of a stage's byte stream
    XferAck = 14,      // join -> host: every piece below N + a bitmap of the next 256
    XferCancel = 15,   // either way: stop (why)
    XferDone = 16,     // join -> host: every file arrived and passed its checks
    // "Back to lobby" after a match (kMpProtocol 28):
    Rejoin = 17,  // join -> host: back from the match to the same room (HELLO's fields + the lobby round it played)
    // Co-op awareness (kMpProtocol 30): presentation only, OUTSIDE the lockstep order stream - never read by the
    // simulation, never acknowledged; a lost one is simply replaced by the next.
    Aware = 18,  // player -> every other player: its building placement, its camera rectangle, its latest pings
};
inline constexpr std::uint8_t kLastMsgType = 18;
inline bool isTransferMessage(MsgType t) { return t >= MsgType::XferRequest && t <= MsgType::XferDone; }

std::optional<MsgType> messageType(std::span<const std::uint8_t> d);  // nullopt: not ours

// Only the fingerprint controls admission. Names and versions explain a rejection to both
// players. A cosmetic mod or a different display name cannot change the result.
struct RulesInfo {
    std::uint64_t hash;
    std::string mods;
    RulesInfo(std::uint64_t fingerprint = 0, std::string label = {}) : hash(fingerprint), mods(std::move(label)) {}
};

struct HelloMsg {
    std::uint32_t protocol = kNetProtocol;
    std::uint64_t rulesHash = 0;
    std::string name;
    std::string rulesMods = {};  // optional tail after the old prefix (after round for REJOIN)
};
std::string rulesMismatch(const RulesInfo& host, const HelloMsg& guest);
// REJOIN: a player of the last match returns to the room's lobby. Its own type, so a host still in the match (its
// NetSession) ignores it instead of answering with that match's START, as it does for a HELLO.
struct RejoinMsg {
    HelloMsg hello;
    std::uint32_t round = 0;  // LobbyState::round of the lobby the match was started from
};
struct WelcomeMsg {
    int player = 0, joined = 0, needed = 0;
};
struct StartMsg {
    int player = 0;
    game::MpStart start;
    // The mesh (lobby starts): per MpStart player, the address the host knows that player's machine by
    // ("@host" = the host itself, "" = a computer player / nobody) - the joiner links to every other player.
    std::vector<std::string> mesh;
};
inline constexpr const char* kMeshHost = "@host";

// AWARE (docs/multiplayer.md "Co-op awareness"): one player's view for its allies. `seq` grows with every datagram (a
// late, reordered one is dropped). The placement is the building type in placement mode and the tile under the
// cursor (type -1: not placing); the camera the world-pixel rectangle the player sees (w = 0: unknown); the pings
// the player's last few map pings (each with its own id, sent again in the next datagrams for about a second, so a
// lost datagram loses none; the receiver shows each id once).
struct AwarePing {
    std::uint16_t id = 0;
    std::int16_t x = 0, y = 0;  // map pixels
    PingMark mark{};
};
struct AwareMsg {
    std::uint8_t player = 0;
    std::uint16_t seq = 0;
    std::int16_t placeType = -1, placeX = 0, placeY = 0;
    std::int16_t camX = 0, camY = 0, camW = 0, camH = 0;
    std::vector<AwarePing> pings;  // at most kMaxAwarePings
};
inline constexpr std::size_t kMaxAwarePings = 50 + kMaxMarkedPings;  // one full second of points and calls
std::vector<std::uint8_t> encodeAware(const AwareMsg& m);
AwareMsg decodeAware(std::span<const std::uint8_t> d);  // throws game::SaveError

std::vector<std::uint8_t> encodeHello(const HelloMsg& m);
std::vector<std::uint8_t> encodeRejoin(const RejoinMsg& m);
std::vector<std::uint8_t> encodeWelcome(const WelcomeMsg& m);
std::vector<std::uint8_t> encodeReject(const std::string& reason);
std::vector<std::uint8_t> encodeStartMsg(int player, const game::MpStart& s, const std::vector<std::string>& mesh = {});
std::vector<std::uint8_t> encodeAbort(int player, const std::string& reason);
// Decoders throw game::SaveError on malformed data.
HelloMsg decodeHello(std::span<const std::uint8_t> d);
RejoinMsg decodeRejoin(std::span<const std::uint8_t> d);
WelcomeMsg decodeWelcome(std::span<const std::uint8_t> d);
std::string decodeReject(std::span<const std::uint8_t> d);
StartMsg decodeStartMsg(std::span<const std::uint8_t> d);
std::pair<int, std::string> decodeAbort(std::span<const std::uint8_t> d);

}  // namespace d2k::net
