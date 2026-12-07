// opend2k-server unit tests: the rendezvous codec, room codes / invite links, and the room logic
// (registration, list, join refusals, relay, limits, expiry) driven directly - no sockets.

#include "../common/rendezvous.hpp"
#include "../src/config.hpp"
#include "../src/server_core.hpp"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

using namespace opend2k;

namespace {

int gFailed = 0, gChecks = 0;
#define CHECK(c)                                                              \
    do {                                                                      \
        ++gChecks;                                                            \
        if (!(c)) {                                                           \
            ++gFailed;                                                        \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                     \
    } while (0)

Endpoint ep(std::uint32_t a, std::uint16_t port) { return Endpoint{(203u << 24) | (0u << 16) | (113u << 8) | a, port}; }

struct Harness {
    ServerConfig cfg;
    ServerCore core;
    std::uint64_t now = 1000;
    std::vector<Outgoing> out;
    explicit Harness(ServerConfig c = {}) : cfg(c), core(c, 12345) {}

    void send(const Endpoint& from, const std::vector<std::uint8_t>& d) {
        out.clear();
        core.handle(from, d, now, out);
    }
    // The last datagram for `to` of type `t` in out (nullptr: none).
    const Outgoing* reply(const Endpoint& to, RvType t) const {
        for (auto it = out.rbegin(); it != out.rend(); ++it)
            if (it->to == to && rvType(it->data) == t) return &*it;
        return nullptr;
    }
    RoomStateMsg host(const Endpoint& from, std::uint64_t key, std::uint8_t flags = kRoomPublic | kRoomOpen, const std::string& pw = "",
                      std::uint8_t maxPlayers = 4, std::uint32_t proto = 1002) {
        HostRegisterMsg m;
        m.key = key;
        m.gameProtocol = proto;
        m.flags = static_cast<std::uint8_t>(flags | (pw.empty() ? 0 : kRoomPassword));
        m.passwordHash = passwordHash(pw);
        m.maxPlayers = maxPlayers;
        m.name = "Test game";
        m.map = "2PLAY1";
        m.version = "0.0.5";
        m.local = {Endpoint{0xC0A80002u, from.port}};
        send(from, encode(m));
        const Outgoing* o = reply(from, RvType::RoomState);
        RoomStateMsg none;
        none.error = RvError::BadRequest;
        return o ? decodeRoomState(o->data) : none;
    }
    JoinStateMsg join(const Endpoint& from, std::uint64_t key, const std::string& code, const std::string& pw = "", std::uint32_t proto = 1002) {
        JoinMsg m;
        m.key = key;
        m.gameProtocol = proto;
        m.code = code;
        m.passwordHash = passwordHash(pw);
        send(from, encode(m));
        const Outgoing* o = reply(from, RvType::JoinState);
        JoinStateMsg none;
        none.error = RvError::BadRequest;
        return o ? decodeJoinState(o->data) : none;
    }
    ListReplyMsg list(const Endpoint& from, std::uint16_t offset = 0) {
        ListMsg m;
        m.offset = offset;
        send(from, encode(m));
        const Outgoing* o = reply(from, RvType::ListReply);
        return o ? decodeListReply(o->data) : ListReplyMsg{};
    }
};

void testCodec() {
    HostRegisterMsg h;
    h.key = 0x1122334455667788ull;
    h.gameProtocol = 1002;
    h.flags = kRoomOpen | kRoomPassword;
    h.passwordHash = 99;
    h.mode = 2;
    h.players = 3;
    h.maxPlayers = 4;
    h.name = std::string(80, 'n');  // clipped to kMaxNameLength
    h.map = "A4V1";
    h.version = "0.0.5";
    h.local = {Endpoint{1, 2}, Endpoint{3, 4}};
    const HostRegisterMsg h2 = decodeHostRegister(encode(h));
    CHECK(h2.key == h.key && h2.gameProtocol == 1002 && h2.flags == h.flags && h2.passwordHash == 99 && h2.mode == 2 && h2.players == 3);
    CHECK(h2.name.size() == kMaxNameLength && h2.map == "A4V1" && h2.local.size() == 2 && h2.local[1] == (Endpoint{3, 4}));
    h.map = "穆阿迪布之穴（大型，4–6 人）";
    CHECK(decodeHostRegister(encode(h)).map == "穆阿迪布之穴（大型，4–6 人");

    RoomStateMsg r;
    r.code = "ABCDEF";
    r.nonce = 7;
    r.you = Endpoint{9, 10};
    r.members = {{1, Endpoint{5, 6}, {Endpoint{7, 8}}}};
    const RoomStateMsg r2 = decodeRoomState(encode(r));
    CHECK(r2.code == "ABCDEF" && r2.nonce == 7 && r2.you == r.you && r2.members.size() == 1 && r2.members[0].local[0] == (Endpoint{7, 8}));

    JoinStateMsg j;
    j.error = RvError::WrongPassword;
    j.code = "QWERTY";
    j.you = 3;
    j.host = {0, Endpoint{1, 1}, {}};
    const JoinStateMsg j2 = decodeJoinState(encode(j));
    CHECK(j2.error == RvError::WrongPassword && j2.you == 3 && j2.host.pub == (Endpoint{1, 1}));

    PunchMsg p{42, 1, 0, true};
    const PunchMsg p2 = decodePunch(encode(p));
    CHECK(p2.nonce == 42 && p2.from == 1 && p2.to == 0 && p2.ack);

    const std::vector<std::uint8_t> payload = {'D', '2', 'K', 'N', 5, 1, 2, 3};
    std::size_t at = 0;
    const auto rs = encodeRelaySend(77, 2, payload);
    const RelaySendHeader rh = decodeRelaySend(rs, at);
    CHECK(rh.key == 77 && rh.to == 2 && std::vector<std::uint8_t>(rs.begin() + static_cast<std::ptrdiff_t>(at), rs.end()) == payload);
    CHECK(rs.size() == payload.size() + kRelaySendOverhead);
    const auto rd = encodeRelayData(4, payload);
    CHECK(decodeRelayData(rd, at) == 4 && rd.size() - at == payload.size() && rd.size() == payload.size() + kRelayDataOverhead);

    CHECK(decodeStatusReply(encodeStatusReply("rooms=1\n")) == "rooms=1\n");
    // Not ours / truncated.
    CHECK(!rvType(payload));
    CHECK(!rvType(std::vector<std::uint8_t>{'D', '2', 'K', 'R'}));
    bool threw = false;
    try {
        auto t = encode(h);
        t.resize(t.size() - 3);
        decodeHostRegister(t);
    } catch (const DecodeError&) {
        threw = true;
    }
    CHECK(threw);
}

void testCodesAndLinks() {
    const std::string c = makeRoomCode(0x123456789abcdefull);
    CHECK(c.size() == 6 && normalizeRoomCode(c) == c);
    CHECK(c.find('I') == std::string::npos && c.find('O') == std::string::npos);
    CHECK(normalizeRoomCode(" abc-def ") == "ABCDEF");
    CHECK(normalizeRoomCode("ABCDE").empty() && normalizeRoomCode("ABCDE0").empty() && normalizeRoomCode("ABCDEFG").empty());
    CHECK(passwordHash("") == 0 && passwordHash("x") != 0 && passwordHash("x") != passwordHash("y"));
    std::string region, code, server;
    CHECK(parseInvite("opend2k://join/KQZRTA", region, code, server) && code == "KQZRTA" && server.empty() && region.empty());
    CHECK(parseInvite("  opend2k://join/kqz-rta/?server=127.0.0.1:47201 ", region, code, server) && code == "KQZRTA" && server == "127.0.0.1:47201");
    CHECK(parseInvite("https://play.opend2k.com/join/EU-KQZRTA", region, code, server) && code == "KQZRTA" && region == "EU");
    CHECK(parseInvite("kqzrta", region, code, server) && code == "KQZRTA" && region.empty());
    CHECK(!parseInvite("ftp://x/join/KQZRTA", region, code, server));
    CHECK(!parseInvite("opend2k://join/KQZ", region, code, server));
    CHECK(makeInviteLink("EU-KQZRTA") == "opend2k://join/EU-KQZRTA");
    CHECK(parseInvite(makeInviteLink("AS-KQZRTA", "10.0.0.1:5000"), region, code, server) && server == "10.0.0.1:5000" && region == "AS");
    // Region-prefixed codes.
    CHECK(parseRoomCode("eu-kqz-rta", region, code) && region == "EU" && code == "KQZRTA");
    CHECK(parseRoomCode(" US KQZRTA ", region, code) && region == "US" && code == "KQZRTA");
    CHECK(parseRoomCode("ASIA1-KQZRTA", region, code) && region == "ASIA1");
    CHECK(!parseRoomCode("EU-KQZRT", region, code) && !parseRoomCode("TOOLONGREGION-KQZRTA", region, code) && !parseRoomCode("E!-KQZRTA", region, code));
    CHECK(displayRoomCode("EU", "KQZRTA") == "EU-KQZRTA" && displayRoomCode("", "KQZRTA") == "KQZRTA");
    CHECK(normalizeRegion(" eu ") == "EU" && normalizeRegion("e-u").empty());
}

void testConfig() {
    ServerConfig c;
    std::string err;
    CHECK(applyConfigValue(c, "port", "47999", err) && c.port == 47999);
    CHECK(applyConfigValue(c, "log_ips", "true", err) && c.logIps);
    CHECK(applyConfigValue(c, "region", "eu", err) && c.region == "EU");
    CHECK(!applyConfigValue(c, "region", "e u!", err));
    CHECK(!applyConfigValue(c, "max_room_size", "1", err));
    CHECK(!applyConfigValue(c, "nonsense", "1", err));
}

void testRoomsAndList() {
    Harness h;
    const Endpoint host = ep(1, 5000), priv = ep(2, 5000), viewer = ep(3, 6000);
    const RoomStateMsg r = h.host(host, 11);
    CHECK(r.error == RvError::Ok && r.code.size() == 6 && r.you == host && r.members.empty() && r.nonce != 0);
    // Refresh: same room, same code.
    const RoomStateMsg again = h.host(host, 11);
    CHECK(again.code == r.code && h.core.stats(h.now).rooms == 1);
    const RoomStateMsg p = h.host(priv, 22, kRoomOpen, "secret");
    CHECK(p.error == RvError::Ok && p.code != r.code);
    const ListReplyMsg l = h.list(viewer);
    CHECK(l.total == 1 && l.rooms.size() == 1 && l.rooms[0].code == r.code && l.rooms[0].name == "Test game" && l.rooms[0].map == "2PLAY1");
    // A started room leaves the list.
    h.host(host, 11, kRoomPublic);
    CHECK(h.list(viewer).total == 0);
    h.host(host, 11, kRoomPublic | kRoomOpen);
    CHECK(h.list(viewer).total == 1);
    // Paging: 20 more public rooms from different addresses.
    for (std::uint16_t i = 0; i < 20; ++i) h.host(ep(100 + i, 7000), 1000 + i);
    const ListReplyMsg page0 = h.list(viewer), page1 = h.list(viewer, static_cast<std::uint16_t>(page0.rooms.size()));
    CHECK(page0.total == 21 && page0.rooms.size() + page1.rooms.size() == 21);
    // Status.
    h.send(viewer, encodeStatusQuery());
    const Outgoing* st = h.reply(viewer, RvType::StatusReply);
    CHECK(st && decodeStatusReply(st->data).find("rooms=22") != std::string::npos);
}

void testRegion() {
    ServerConfig cfg;
    cfg.region = "EU";
    cfg.maxRooms = 1;
    Harness h(cfg);
    const Endpoint host = ep(1, 5000), a = ep(2, 5001);
    const RoomStateMsg r = h.host(host, 11);
    CHECK(r.region == "EU");
    // A code with its region in front (as players see it) joins; so does the bare code.
    const JoinStateMsg j = h.join(a, 21, "EU-" + r.code);
    CHECK(j.error == RvError::Ok && j.region == "EU");
    CHECK(h.list(ep(3, 1)).region == "EU");
    h.send(ep(3, 1), encodeStatusQuery());
    const Outgoing* st = h.reply(ep(3, 1), RvType::StatusReply);
    const std::string text = st ? decodeStatusReply(st->data) : std::string();
    CHECK(text.find("region=EU\n") != std::string::npos && text.find("full=1\n") != std::string::npos);  // max_rooms = 1 reached
}

void testJoin() {
    Harness h;
    const Endpoint host = ep(1, 5000), a = ep(2, 5001), b = ep(3, 5002), c = ep(4, 5003);
    const std::string code = h.host(host, 11, kRoomOpen, "pw", 3).code;  // private, password, 3 players
    CHECK(h.join(a, 21, "ZZZZZZ", "pw").error == RvError::NoSuchRoom);
    CHECK(h.join(a, 21, code, "nope").error == RvError::WrongPassword);
    CHECK(h.join(a, 21, code, "pw", 999).error == RvError::VersionMismatch);
    const JoinStateMsg ok = h.join(a, 21, code, "pw");
    CHECK(ok.error == RvError::Ok && ok.you == 1 && ok.host.pub == host && ok.yourPublic == a && ok.host.local.size() == 1);
    // The host hears of the new member at once.
    const Outgoing* toHost = h.reply(host, RvType::RoomState);
    CHECK(toHost && decodeRoomState(toHost->data).members.size() == 1 && decodeRoomState(toHost->data).members[0].pub == a);
    CHECK(decodeRoomState(toHost->data).nonce == ok.nonce);
    // Lower-case, dashed code works; a refresh does not add a member.
    CHECK(h.join(a, 21, code.substr(0, 3) + "-" + code.substr(3), "pw").you == 1 && h.core.roomMembers(code) == 2);
    const JoinStateMsg ok2 = h.join(b, 31, code, "pw");
    CHECK(ok2.error == RvError::Ok && ok2.you == 2);
    CHECK(h.join(c, 41, code, "pw").error == RvError::RoomFull);
    // Leave frees the place; ids are not reused.
    h.send(b, encode(LeaveMsg{31}));
    CHECK(h.core.roomMembers(code) == 2);
    CHECK(h.join(c, 41, code, "pw").you == 3);
    // A started game takes no joiners.
    const Endpoint host2 = ep(9, 5000);
    const std::string code2 = h.host(host2, 91, kRoomPublic).code;  // public, not open
    CHECK(h.join(ep(10, 1), 101, code2).error == RvError::AlreadyStarted);
    // The host leaves: the room closes.
    h.send(host, encode(LeaveMsg{11}));
    CHECK(!h.core.hasRoom(code) && h.core.stats(h.now).clients == 1);  // only host2 is left
}

void testRelay() {
    ServerConfig cfg;
    cfg.relayKBps = 4;
    cfg.relayBurstKB = 4;
    cfg.relayPacketsPerS = 1000;
    Harness h(cfg);
    const Endpoint host = ep(1, 5000), a = ep(2, 5001), stranger = ep(3, 5002);
    const std::string code = h.host(host, 11).code;
    CHECK(h.join(a, 21, code).error == RvError::Ok);
    const std::vector<std::uint8_t> game = {'D', '2', 'K', 'N', 5, 9, 9};
    h.send(a, encodeRelaySend(21, 0, game));
    const Outgoing* o = h.reply(host, RvType::RelayData);
    std::size_t at = 0;
    CHECK(o && decodeRelayData(o->data, at) == 1 && std::vector<std::uint8_t>(o->data.begin() + static_cast<std::ptrdiff_t>(at), o->data.end()) == game);
    h.send(host, encodeRelaySend(11, 1, game));
    CHECK(h.reply(a, RvType::RelayData) != nullptr);
    // Wrong key, a stranger, an unknown member, to oneself: dropped.
    h.send(a, encodeRelaySend(999, 0, game));
    CHECK(h.out.empty());
    h.send(stranger, encodeRelaySend(21, 0, game));
    CHECK(h.out.empty());
    h.send(a, encodeRelaySend(21, 7, game));
    CHECK(h.out.empty());
    h.send(a, encodeRelaySend(21, 1, game));
    CHECK(h.out.empty());
    // Too large.
    h.send(a, encodeRelaySend(21, 0, std::vector<std::uint8_t>(20000, 1)));
    CHECK(h.out.empty());
    // Bandwidth: 4 KB burst at 4 KB/s; 1000-byte packets: about four pass, then drops; a second later more pass.
    int passed = 0;
    for (int i = 0; i < 20; ++i) {
        h.send(a, encodeRelaySend(21, 0, std::vector<std::uint8_t>(1000, 2)));
        passed += h.reply(host, RvType::RelayData) != nullptr;
    }
    CHECK(passed >= 3 && passed <= 5);
    h.now += 1000;
    h.send(a, encodeRelaySend(21, 0, std::vector<std::uint8_t>(1000, 2)));
    CHECK(h.reply(host, RvType::RelayData) != nullptr);
    const ServerStats s = h.core.stats(h.now);
    CHECK(s.relayDropped >= 15 && s.relayPackets >= 5);
}

void testLimits() {
    ServerConfig cfg;
    cfg.maxRoomsPerIp = 2;
    cfg.maxRooms = 3;
    cfg.joinAttemptsPerMin = 12;
    Harness h(cfg);
    // Per IP rooms.
    CHECK(h.host(ep(1, 1), 1).error == RvError::Ok);
    CHECK(h.host(ep(1, 2), 2).error == RvError::Ok);
    CHECK(h.host(ep(1, 3), 3).error == RvError::TooManyFromAddress);
    CHECK(h.host(ep(2, 1), 4).error == RvError::Ok);
    CHECK(h.host(ep(3, 1), 5).error == RvError::ServerFull);
    // Guessing codes: a few tries, then RateLimited.
    int limited = 0;
    for (int i = 0; i < 10; ++i) limited += h.join(ep(50, 1), 77, "AAAAAA").error == RvError::RateLimited;
    CHECK(limited >= 5);
    h.now += 60000;
    CHECK(h.join(ep(50, 1), 77, "AAAAAA").error == RvError::NoSuchRoom);
    // Control flood: datagrams beyond the per-IP budget get no answer.
    ServerConfig c2;
    c2.controlPerS = 5;
    c2.controlBurst = 5;
    Harness f(c2);
    int answered = 0;
    for (int i = 0; i < 30; ++i) {
        f.send(ep(60, 1), encodeStatusQuery());
        answered += !f.out.empty();
    }
    CHECK(answered == 5);
}

void testExpiry() {
    ServerConfig cfg;
    cfg.roomIdleTimeoutS = 20;
    cfg.memberTimeoutS = 20;
    cfg.roomMaxAgeH = 1;
    Harness h(cfg);
    const Endpoint host = ep(1, 5000), a = ep(2, 5001);
    const std::string code = h.host(host, 11).code;
    CHECK(h.join(a, 21, code).error == RvError::Ok);
    // The host keeps refreshing, the joiner goes silent: it times out, the room stays.
    for (int s = 0; s < 25; ++s) {
        h.now += 1000;
        h.host(host, 11);
        h.core.tick(h.now);
    }
    CHECK(h.core.hasRoom(code) && h.core.roomMembers(code) == 1);
    // Relay traffic counts as alive (no keepalive needed in a game).
    CHECK(h.join(a, 21, code).error == RvError::Ok);
    for (int s = 0; s < 25; ++s) {
        h.now += 1000;
        h.send(host, encodeRelaySend(11, 2, std::vector<std::uint8_t>{1}));
        h.send(a, encodeRelaySend(21, 0, std::vector<std::uint8_t>{1}));
        h.core.tick(h.now);
    }
    CHECK(h.core.roomMembers(code) == 2);
    // The host goes silent: the room closes and its code is free.
    h.now += 21000;
    h.core.tick(h.now);
    CHECK(!h.core.hasRoom(code) && h.core.stats(h.now).clients == 0);
    // Old rooms close even when alive.
    const std::string code2 = h.host(host, 12).code;
    for (int m = 0; m < 61; ++m) {
        h.now += 60000;
        h.host(host, 12);
        h.core.tick(h.now);
    }
    CHECK(!h.core.hasRoom(code2) || h.core.stats(h.now).roomsCreated >= 3);
}

// The game's mesh (docs/multiplayer.md section 12 "Internet games"): every joiner hears about the other joiners, the
// relay forwards between joiners, and a started game outlives its host (Leave or silence); a lobby still closes.
void testMesh() {
    ServerConfig cfg;
    cfg.roomIdleTimeoutS = 20;
    cfg.memberTimeoutS = 20;
    Harness h(cfg);
    const Endpoint host = ep(1, 5000), a = ep(2, 5001), b = ep(3, 5002);
    const std::string code = h.host(host, 11).code;
    CHECK(h.join(a, 21, code).error == RvError::Ok);
    const JoinStateMsg jb = h.join(b, 31, code);
    CHECK(jb.error == RvError::Ok && jb.peers.size() == 1 && jb.peers[0].id == 1 && jb.peers[0].pub == a);
    const JoinStateMsg ja = h.join(a, 21, code);  // a's keepalive now lists b
    CHECK(ja.peers.size() == 1 && ja.peers[0].id == 2 && ja.peers[0].pub == b);
    // The codec: the trailing list round-trips, and a JoinState without it (an older server) decodes with none.
    CHECK(decodeJoinState(encode(jb)).peers.size() == 1);
    {
        JoinStateMsg old = jb;
        old.peers.clear();
        std::vector<std::uint8_t> d = encode(old);
        d.pop_back();  // (no count byte at all)
        CHECK(decodeJoinState(d).peers.empty());
    }
    // Joiner to joiner through the relay.
    const std::vector<std::uint8_t> game = {'D', '2', 'K', 'N', 1};
    h.send(a, encodeRelaySend(21, 2, game));
    const Outgoing* o = h.reply(b, RvType::RelayData);
    std::size_t at = 0;
    CHECK(o && decodeRelayData(o->data, at) == 1);
    // A lobby whose host leaves closes.
    {
        const Endpoint h2 = ep(9, 9000), c = ep(10, 9001);
        const std::string code2 = h.host(h2, 91).code;
        CHECK(h.join(c, 92, code2).error == RvError::Ok);
        h.send(h2, encode(LeaveMsg{91}));
        CHECK(!h.core.hasRoom(code2));
    }
    // The game starts (the host marks the room closed), then the host leaves: the room stays for a and b.
    h.host(host, 11, kRoomPublic);
    h.send(host, encode(LeaveMsg{11}));
    CHECK(h.core.hasRoom(code) && h.core.roomMembers(code) == 3);
    h.send(a, encodeRelaySend(21, 2, game));
    CHECK(h.reply(b, RvType::RelayData) != nullptr);
    h.send(b, encodeRelaySend(31, 0, game));  // nothing goes to the departed host
    CHECK(h.out.empty());
    CHECK(h.join(a, 21, code).error == RvError::Ok);  // keepalives still answered
    CHECK(h.join(ep(4, 1), 41, code).error == RvError::AlreadyStarted);
    // The relay keeps them alive; one leaves, then the other: the room closes.
    for (int s = 0; s < 25; ++s) {
        h.now += 1000;
        h.send(a, encodeRelaySend(21, 2, game));
        h.send(b, encodeRelaySend(31, 1, game));
        h.core.tick(h.now);
    }
    CHECK(h.core.hasRoom(code));
    h.send(a, encode(LeaveMsg{21}));
    CHECK(h.core.hasRoom(code));
    h.send(b, encode(LeaveMsg{31}));
    CHECK(!h.core.hasRoom(code) && h.core.stats(h.now).clients == 0);
    // A started game whose host goes silent also goes on; the joiners' silence then ends it.
    const Endpoint host3 = ep(5, 5100), d = ep(6, 5101), e = ep(7, 5102);
    const std::string code3 = h.host(host3, 51).code;
    CHECK(h.join(d, 61, code3).error == RvError::Ok && h.join(e, 71, code3).error == RvError::Ok);
    h.host(host3, 51, kRoomPublic);
    for (int s = 0; s < 25; ++s) {
        h.now += 1000;
        h.send(d, encodeRelaySend(61, 2, game));
        h.send(e, encodeRelaySend(71, 1, game));
        h.core.tick(h.now);
    }
    CHECK(h.core.hasRoom(code3));
    h.send(d, encodeRelaySend(61, 2, game));
    CHECK(h.reply(e, RvType::RelayData) != nullptr);
    h.now += 21000;
    h.core.tick(h.now);
    CHECK(!h.core.hasRoom(code3) && h.core.stats(h.now).clients == 0 && h.core.stats(h.now).rooms == 0);
}

// --- statistics -----------------------------------------------------------------------------------

std::string statusValue(const std::string& text, const std::string& key) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line))
        if (line.compare(0, key.size() + 1, key + "=") == 0) return line.substr(key.size() + 1);
    return "<none>";
}

// Registers (or refreshes) a room with the details the stats look at.
RoomStateMsg registerRoom(Harness& h, const Endpoint& from, std::uint64_t key, bool open, int mode, const std::string& map,
                          const std::vector<std::uint8_t>& houses, bool withHouses = true) {
    HostRegisterMsg m;
    m.key = key;
    m.gameProtocol = 1002;
    m.flags = static_cast<std::uint8_t>(kRoomPublic | (open ? kRoomOpen : 0));
    m.mode = static_cast<std::uint8_t>(mode);
    m.players = 2;
    m.maxPlayers = 4;
    m.name = "SECRET NAME";
    m.map = map;
    m.version = "0.0.4";
    m.local = {Endpoint{0xC0A80002u, from.port}};
    if (withHouses) m.houses = houses;
    h.send(from, encode(m));
    const Outgoing* o = h.reply(from, RvType::RoomState);
    return o ? decodeRoomState(o->data) : RoomStateMsg{};
}

void testStats() {
    // The wire format: the house tail is optional in both directions.
    {
        HostRegisterMsg m;
        m.key = 5;
        m.houses = {0, 1, 2, 7};
        CHECK(decodeHostRegister(encode(m)).houses == m.houses);
        auto old = encode(m);
        old.resize(old.size() - 5);  // what an old client sent: no tail
        const HostRegisterMsg o = decodeHostRegister(old);
        CHECK(o.key == 5 && o.houses.empty());
    }
    std::int64_t clock = 1700000000;  // a Tuesday 2023-11-14 22:13:20 UTC
    Harness h;
    h.core.utcNow = [&] { return clock; };
    const Endpoint h1 = ep(1, 7001), h2 = ep(2, 7002), h3 = ep(3, 7003), c1 = ep(11, 7011);
    // Nothing yet.
    std::string st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_total") == "0" && statusValue(st, "games_running") == "0" && statusValue(st, "top_map_1") == "<none>");
    // A versus lobby: open, not counted as a game.
    const std::string code1 = registerRoom(h, h1, 101, true, 0, "Arena", {}).code;
    CHECK(h.join(c1, 111, code1).error == RvError::Ok);
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "lobbies_open") == "1" && statusValue(st, "games_running") == "0" && statusValue(st, "games_total") == "0" &&
          statusValue(st, "players_online") == "2");
    // It starts (open flag cleared, houses reported): counted once, however often the host refreshes.
    registerRoom(h, h1, 101, false, 0, "Arena", {0, 1});
    registerRoom(h, h1, 101, false, 0, "Arena", {0, 1});
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_total") == "1" && statusValue(st, "games_today") == "1" && statusValue(st, "games_week") == "1" &&
          statusValue(st, "games_running") == "1" && statusValue(st, "lobbies_open") == "0" && statusValue(st, "mode_versus") == "1" &&
          statusValue(st, "house_atreides") == "1" && statusValue(st, "house_harkonnen") == "1" && statusValue(st, "house_ordos") == "0" &&
          statusValue(st, "top_map_1") == "1:Arena");
    // A co-op mission from an OLD client (no houses): counted, no house picks.
    const std::string code2 = registerRoom(h, h2, 102, true, 2, "Atreides 3", {}, false).code;
    registerRoom(h, h2, 102, false, 2, "Atreides 3", {}, false);
    registerRoom(h, h3, 103, false, 1, "Arena", {2, 5});  // registered already started (co-op skirmish); house 5 = other
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_total") == "3" && statusValue(st, "mode_coop_campaign") == "1" && statusValue(st, "mode_coop_skirmish") == "1" &&
          statusValue(st, "top_mission_1") == "1:Atreides 3" && statusValue(st, "top_map_1") == "2:Arena" && statusValue(st, "house_ordos") == "1" &&
          statusValue(st, "house_other") == "1" && statusValue(st, "games_running") == "3");
    CHECK(h.core.hasRoom(code2));
    // The game of room 1 ends 10 minutes later (everybody leaves): the average length.
    h.now += 600000;
    h.send(c1, encode(LeaveMsg{111}));
    h.send(h1, encode(LeaveMsg{101}));
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_running") == "2" && statusValue(st, "timed_games") == "1" && statusValue(st, "avg_game_s") == "600");
    // (a game that ends within 30 s would not count towards the average)
    h.send(h2, encode(LeaveMsg{102}));
    CHECK(statusValue(h.core.statusText(h.now), "timed_games") == "2");  // (it ran 600 s as well)
    // No privacy leaks: nothing of the room name / keys in the reply.
    CHECK(h.core.statusText(h.now).find("SECRET") == std::string::npos);
    // Day / week buckets: the next day the "today" counter reads 0, the week still counts; next Monday both.
    clock += 86400;  // Wednesday
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_today") == "0" && statusValue(st, "games_week") == "3" && statusValue(st, "games_total") == "3");
    clock += 5 * 86400;  // Monday 2023-11-20
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_week") == "0");
    const Endpoint h4 = ep(4, 7004);
    registerRoom(h, h4, 104, false, 0, "Dunes", {1});
    st = h.core.statusText(h.now);
    CHECK(statusValue(st, "games_today") == "1" && statusValue(st, "games_week") == "1" && statusValue(st, "games_total") == "4");

    // Persistence: JSON round trip keeps everything; a damaged file is refused.
    const std::string json = h.core.gameStats().toJson();
    GameStats back;
    CHECK(GameStats::fromJson(json, back) && back.total == 4 && back.modes[0] == 2 && back.houses[1] == 2 && back.maps["Arena"] == 2 &&
          back.missions["Atreides 3"] == 1 && back.timedGames == 2 && back.durationS == 1200);
    CHECK(back.toJson() == json);
    GameStats junk;
    CHECK(!GameStats::fromJson("not json", junk) && !GameStats::fromJson("{\"version\": 2}", junk) && !GameStats::fromJson("{\"version\": 1, \"maps\": {", junk));
    // A fresh core given the loaded counters continues them (a restart); the same day keeps "today".
    Harness h5;
    h5.core.utcNow = [&] { return clock; };
    h5.core.setGameStats(back);
    st = h5.core.statusText(h5.now);
    CHECK(statusValue(st, "games_total") == "4" && statusValue(st, "games_today") == "1" && statusValue(st, "top_map_1") == "2:Arena");
    // The file: written atomically, no temp file left behind.
    const std::string path = "server_test_stats.json";
    CHECK(writeFileAtomic(path, json));
    std::string text;
    CHECK(readFile(path, text) && text == json);
    std::FILE* tmp = std::fopen((path + ".tmp").c_str(), "rb");
    CHECK(tmp == nullptr);
    if (tmp) std::fclose(tmp);
    std::remove(path.c_str());
    // A flood of invented map names cannot grow the table without limit.
    GameStats flood;
    for (int i = 0; i < 2000; ++i) flood.gameStarted(clock, 0, "map " + std::to_string(i), {});
    CHECK(flood.maps.size() <= kStatsMaxKeys && flood.total == 2000);
    CHECK(GameStats::top(flood.maps, 10).size() == 10);
}

}  // namespace

int main() {
    testCodec();
    testCodesAndLinks();
    testConfig();
    testRoomsAndList();
    testJoin();
    testRegion();
    testRelay();
    testLimits();
    testExpiry();
    testMesh();
    testStats();
    std::printf("server_test: %d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
