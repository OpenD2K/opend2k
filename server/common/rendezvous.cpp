// The OpenD2K rendezvous protocol codec (server/common/rendezvous.hpp).

#include "rendezvous.hpp"
#include "utf8.hpp"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace opend2k {

namespace {

class Writer {
public:
    explicit Writer(RvType t) {
        u32(kRendezvousMagic);
        u8(static_cast<std::uint8_t>(t));
        u8(kRendezvousVersion);
    }
    void u8(std::uint8_t v) { b_.push_back(v); }
    void u16(std::uint16_t v) {
        u8(static_cast<std::uint8_t>(v));
        u8(static_cast<std::uint8_t>(v >> 8));
    }
    void u32(std::uint32_t v) {
        u16(static_cast<std::uint16_t>(v));
        u16(static_cast<std::uint16_t>(v >> 16));
    }
    void u64(std::uint64_t v) {
        u32(static_cast<std::uint32_t>(v));
        u32(static_cast<std::uint32_t>(v >> 32));
    }
    void str(const std::string& s) {
        const std::size_t n = std::min<std::size_t>(s.size(), 255);
        u8(static_cast<std::uint8_t>(n));
        b_.insert(b_.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(n));
    }
    void ep(const Endpoint& e) {
        u32(e.ip);
        u16(e.port);
    }
    void eps(const std::vector<Endpoint>& v) {
        const std::size_t n = std::min<std::size_t>(v.size(), kMaxLocalCandidates);
        u8(static_cast<std::uint8_t>(n));
        for (std::size_t i = 0; i < n; ++i) ep(v[i]);
    }
    void bytes(std::span<const std::uint8_t> d) { b_.insert(b_.end(), d.begin(), d.end()); }
    std::vector<std::uint8_t> take() { return std::move(b_); }

private:
    std::vector<std::uint8_t> b_;
};

class Reader {
public:
    Reader(std::span<const std::uint8_t> d, RvType expect) : d_(d) {
        if (u32() != kRendezvousMagic) throw DecodeError("rv: magic");
        if (u8() != static_cast<std::uint8_t>(expect)) throw DecodeError("rv: type");
        if (u8() != kRendezvousVersion) throw DecodeError("rv: version");
    }
    bool more() const { return p_ < d_.size(); }
    std::uint8_t u8() {
        need(1);
        return d_[p_++];
    }
    std::uint16_t u16() {
        const std::uint16_t lo = u8();
        return static_cast<std::uint16_t>(lo | (std::uint16_t(u8()) << 8));
    }
    std::uint32_t u32() {
        const std::uint32_t lo = u16();
        return lo | (std::uint32_t(u16()) << 16);
    }
    std::uint64_t u64() {
        const std::uint64_t lo = u32();
        return lo | (std::uint64_t(u32()) << 32);
    }
    std::string str(std::size_t maxLen = 255) {
        const std::size_t n = u8();
        need(n);
        std::string s(reinterpret_cast<const char*>(d_.data() + p_), n);
        p_ += n;
        if (s.size() > maxLen) s.resize(maxLen);
        for (char& c : s)
            if (static_cast<unsigned char>(c) < 32) c = ' ';
        return s;
    }
    Endpoint ep() {
        Endpoint e;
        e.ip = u32();
        e.port = u16();
        return e;
    }
    std::vector<Endpoint> eps() {
        const int n = u8();
        if (n > kMaxLocalCandidates) throw DecodeError("rv: too many endpoints");
        std::vector<Endpoint> v;
        for (int i = 0; i < n; ++i) v.push_back(ep());
        return v;
    }
    std::size_t pos() const { return p_; }
    bool atEnd() const { return p_ >= d_.size(); }

private:
    void need(std::size_t n) const {
        if (p_ + n > d_.size()) throw DecodeError("rv: truncated");
    }
    std::span<const std::uint8_t> d_;
    std::size_t p_ = 0;
};

void writeMember(Writer& w, const MemberInfo& m) {
    w.u8(m.id);
    w.ep(m.pub);
    w.eps(m.local);
}
MemberInfo readMember(Reader& r) {
    MemberInfo m;
    m.id = r.u8();
    m.pub = r.ep();
    m.local = r.eps();
    return m;
}

}  // namespace

const char* rvErrorText(RvError e) {
    switch (e) {
    case RvError::Ok: return "ok";
    case RvError::NoSuchRoom: return "No game with this room code (it may have closed)";
    case RvError::WrongPassword: return "Wrong password";
    case RvError::RoomFull: return "The game is full";
    case RvError::AlreadyStarted: return "The game has already started";
    case RvError::VersionMismatch: return "The host plays another version of OpenD2K";
    case RvError::RateLimited: return "Too many attempts - wait a moment and try again";
    case RvError::ServerFull: return "The online server is full - try again later";
    case RvError::TooManyFromAddress: return "Too many games from this address";
    case RvError::BadRequest: return "The online server did not understand the request";
    }
    return "error";
}

std::optional<RvType> rvType(std::span<const std::uint8_t> d) {
    if (d.size() < 6) return std::nullopt;
    const std::uint32_t magic = std::uint32_t(d[0]) | (std::uint32_t(d[1]) << 8) | (std::uint32_t(d[2]) << 16) | (std::uint32_t(d[3]) << 24);
    if (magic != kRendezvousMagic || d[5] != kRendezvousVersion) return std::nullopt;
    if (d[4] < 1 || d[4] > static_cast<std::uint8_t>(RvType::StatusReply)) return std::nullopt;
    return static_cast<RvType>(d[4]);
}

std::vector<std::uint8_t> encode(const HostRegisterMsg& m) {
    Writer w(RvType::HostRegister);
    w.u64(m.key);
    w.u32(m.gameProtocol);
    w.u8(m.flags);
    w.u64(m.passwordHash);
    w.u8(m.mode);
    w.u8(m.players);
    w.u8(m.maxPlayers);
    w.str(clipUtf8(m.name, kMaxNameLength));
    w.str(clipUtf8(m.map, kMaxNameLength));
    w.str(clipUtf8(m.version, kMaxNameLength));
    w.eps(m.local);
    const std::size_t nh = std::min<std::size_t>(m.houses.size(), kMaxHouses);
    w.u8(static_cast<std::uint8_t>(nh));
    for (std::size_t i = 0; i < nh; ++i) w.u8(m.houses[i]);
    return w.take();
}

HostRegisterMsg decodeHostRegister(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::HostRegister);
    HostRegisterMsg m;
    m.key = r.u64();
    m.gameProtocol = r.u32();
    m.flags = r.u8();
    m.passwordHash = r.u64();
    m.mode = r.u8();
    m.players = r.u8();
    m.maxPlayers = r.u8();
    m.name = r.str(kMaxNameLength);
    m.map = r.str(kMaxNameLength);
    m.version = r.str(kMaxNameLength);
    m.local = r.eps();
    if (r.more()) {  // (an old client ends here)
        const std::size_t nh = std::min<std::size_t>(r.u8(), kMaxHouses);
        for (std::size_t i = 0; i < nh && r.more(); ++i) m.houses.push_back(r.u8());
    }
    return m;
}

std::vector<std::uint8_t> encode(const RoomStateMsg& m) {
    Writer w(RvType::RoomState);
    w.u8(static_cast<std::uint8_t>(m.error));
    w.str(m.region);
    w.str(m.code);
    w.u64(m.nonce);
    w.ep(m.you);
    w.u8(static_cast<std::uint8_t>(std::min<std::size_t>(m.members.size(), 255)));
    for (std::size_t i = 0; i < m.members.size() && i < 255; ++i) writeMember(w, m.members[i]);
    return w.take();
}

RoomStateMsg decodeRoomState(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::RoomState);
    RoomStateMsg m;
    m.error = static_cast<RvError>(r.u8());
    m.region = r.str(kMaxRegionLength);
    m.code = r.str(kRoomCodeLength);
    m.nonce = r.u64();
    m.you = r.ep();
    const int n = r.u8();
    for (int i = 0; i < n; ++i) m.members.push_back(readMember(r));
    return m;
}

std::vector<std::uint8_t> encode(const JoinMsg& m) {
    Writer w(RvType::Join);
    w.u64(m.key);
    w.u32(m.gameProtocol);
    w.str(m.code);
    w.u64(m.passwordHash);
    w.eps(m.local);
    return w.take();
}

JoinMsg decodeJoin(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::Join);
    JoinMsg m;
    m.key = r.u64();
    m.gameProtocol = r.u32();
    m.code = r.str(16);
    m.passwordHash = r.u64();
    m.local = r.eps();
    return m;
}

std::vector<std::uint8_t> encode(const JoinStateMsg& m) {
    Writer w(RvType::JoinState);
    w.u8(static_cast<std::uint8_t>(m.error));
    w.str(m.region);
    w.str(m.code);
    w.u8(m.you);
    w.u64(m.nonce);
    w.ep(m.yourPublic);
    writeMember(w, m.host);
    // The other joiners (the mesh: every member links to every member). A trailing list: an older decoder stops
    // before it, a newer one reads none from an older server.
    const std::size_t n = std::min<std::size_t>(m.peers.size(), 255);
    w.u8(static_cast<std::uint8_t>(n));
    for (std::size_t i = 0; i < n; ++i) writeMember(w, m.peers[i]);
    return w.take();
}

JoinStateMsg decodeJoinState(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::JoinState);
    JoinStateMsg m;
    m.error = static_cast<RvError>(r.u8());
    m.region = r.str(kMaxRegionLength);
    m.code = r.str(16);
    m.you = r.u8();
    m.nonce = r.u64();
    m.yourPublic = r.ep();
    m.host = readMember(r);
    if (!r.atEnd()) {
        const int n = r.u8();
        for (int i = 0; i < n; ++i) m.peers.push_back(readMember(r));
    }
    return m;
}

std::vector<std::uint8_t> encode(const LeaveMsg& m) {
    Writer w(RvType::Leave);
    w.u64(m.key);
    return w.take();
}

LeaveMsg decodeLeave(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::Leave);
    LeaveMsg m;
    m.key = r.u64();
    return m;
}

std::vector<std::uint8_t> encode(const ListMsg& m) {
    Writer w(RvType::List);
    w.u32(m.gameProtocol);
    w.u16(m.offset);
    return w.take();
}

ListMsg decodeList(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::List);
    ListMsg m;
    m.gameProtocol = r.u32();
    m.offset = r.u16();
    return m;
}

std::vector<std::uint8_t> encode(const ListReplyMsg& m) {
    Writer w(RvType::ListReply);
    w.str(m.region);
    w.u16(m.total);
    w.u16(m.offset);
    w.u8(static_cast<std::uint8_t>(std::min<std::size_t>(m.rooms.size(), 255)));
    for (std::size_t i = 0; i < m.rooms.size() && i < 255; ++i) {
        const RoomListing& g = m.rooms[i];
        w.str(g.code);
        w.str(clipUtf8(g.name, kMaxNameLength));
        w.str(clipUtf8(g.map, kMaxNameLength));
        w.str(clipUtf8(g.version, kMaxNameLength));
        w.u8(g.mode);
        w.u8(g.players);
        w.u8(g.maxPlayers);
        w.u8(g.flags);
        w.u32(g.gameProtocol);
    }
    return w.take();
}

ListReplyMsg decodeListReply(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::ListReply);
    ListReplyMsg m;
    m.region = r.str(kMaxRegionLength);
    m.total = r.u16();
    m.offset = r.u16();
    const int n = r.u8();
    for (int i = 0; i < n; ++i) {
        RoomListing g;
        g.code = r.str(kRoomCodeLength);
        g.name = r.str(kMaxNameLength);
        g.map = r.str(kMaxNameLength);
        g.version = r.str(kMaxNameLength);
        g.mode = r.u8();
        g.players = r.u8();
        g.maxPlayers = r.u8();
        g.flags = r.u8();
        g.gameProtocol = r.u32();
        m.rooms.push_back(std::move(g));
    }
    return m;
}

std::vector<std::uint8_t> encode(const PunchMsg& m) {
    Writer w(RvType::Punch);
    w.u64(m.nonce);
    w.u8(m.from);
    w.u8(m.to);
    w.u8(m.ack ? 1 : 0);
    w.u32(m.stamp);
    return w.take();
}

PunchMsg decodePunch(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::Punch);
    PunchMsg m;
    m.nonce = r.u64();
    m.from = r.u8();
    m.to = r.u8();
    m.ack = r.u8() != 0;
    m.stamp = r.u32();
    return m;
}

std::vector<std::uint8_t> encodeRelaySend(std::uint64_t key, std::uint8_t to, std::span<const std::uint8_t> payload) {
    Writer w(RvType::RelaySend);
    w.u64(key);
    w.u8(to);
    w.bytes(payload);
    return w.take();
}

RelaySendHeader decodeRelaySend(std::span<const std::uint8_t> d, std::size_t& payloadOffset) {
    Reader r(d, RvType::RelaySend);
    RelaySendHeader h;
    h.key = r.u64();
    h.to = r.u8();
    payloadOffset = r.pos();
    return h;
}

std::vector<std::uint8_t> encodeRelayData(std::uint8_t from, std::span<const std::uint8_t> payload) {
    Writer w(RvType::RelayData);
    w.u8(from);
    w.bytes(payload);
    return w.take();
}

std::uint8_t decodeRelayData(std::span<const std::uint8_t> d, std::size_t& payloadOffset) {
    Reader r(d, RvType::RelayData);
    const std::uint8_t from = r.u8();
    payloadOffset = r.pos();
    return from;
}

std::vector<std::uint8_t> encodeStatusQuery() {
    Writer w(RvType::Status);
    return w.take();
}

std::vector<std::uint8_t> encodeStatusReply(const std::string& text) {
    Writer w(RvType::StatusReply);
    const std::size_t n = std::min<std::size_t>(text.size(), 60000);
    w.u16(static_cast<std::uint16_t>(n));
    w.bytes(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(text.data()), n));
    return w.take();
}

std::string decodeStatusReply(std::span<const std::uint8_t> d) {
    Reader r(d, RvType::StatusReply);
    const std::size_t n = r.u16();
    const std::size_t at = r.pos();
    if (at + n > d.size()) throw DecodeError("rv: truncated status");
    return std::string(reinterpret_cast<const char*>(d.data() + at), n);
}

// --- codes, passwords, links -------------------------------------------------------------------

std::string makeRoomCode(std::uint64_t random) {
    constexpr std::uint64_t n = sizeof kRoomCodeAlphabet - 1;
    std::string s;
    for (std::size_t i = 0; i < kRoomCodeLength; ++i) {
        s += kRoomCodeAlphabet[random % n];
        random /= n;
    }
    return s;
}

std::string normalizeRoomCode(const std::string& text) {
    std::string s;
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (c == ' ' || c == '-' || c == '\t') continue;
        const char up = static_cast<char>(std::toupper(u));
        if (std::string_view(kRoomCodeAlphabet).find(up) == std::string_view::npos) return {};
        s += up;
    }
    return s.size() == kRoomCodeLength ? s : std::string();
}

std::string normalizeRegion(const std::string& text) {
    std::string s;
    for (char c : text) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isspace(u)) continue;
        if (!std::isalnum(u) || u >= 128) return {};
        s += static_cast<char>(std::toupper(u));
    }
    return s.size() <= kMaxRegionLength ? s : std::string();
}

bool parseRoomCode(const std::string& text, std::string& region, std::string& code) {
    std::string t = text;
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(0, 1);
    auto squash = [](const std::string& x) {
        std::string s;
        for (char c : x)
            if (c != '-' && !std::isspace(static_cast<unsigned char>(c))) s += static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    };
    region.clear();
    const std::string all = squash(t);
    if (all.size() == kRoomCodeLength) {  // a bare code ("K7Q-Z3M" too)
        code = normalizeRoomCode(all);
        return !code.empty();
    }
    // REGION-CODE / "REGION CODE": the first separator ends the region; without one, the last 6 are the code.
    const auto sep = t.find_first_of("- \t");
    std::string left, right;
    if (sep != std::string::npos) {
        left = t.substr(0, sep);
        right = squash(t.substr(sep + 1));
    } else {
        if (all.size() <= kRoomCodeLength) return false;
        left = all.substr(0, all.size() - kRoomCodeLength);
        right = all.substr(all.size() - kRoomCodeLength);
    }
    region = normalizeRegion(left);
    code = normalizeRoomCode(right);
    return !region.empty() && !code.empty();
}

std::string displayRoomCode(const std::string& region, const std::string& code) {
    return region.empty() ? code : region + "-" + code;
}

std::uint64_t passwordHash(const std::string& password) {
    if (password.empty()) return 0;
    std::uint64_t h = 0xcbf29ce484222325ull;
    auto mix = [&h](const std::string& s) {
        for (char c : s) {
            h ^= static_cast<unsigned char>(c);
            h *= 0x100000001b3ull;
        }
    };
    mix("OpenD2K room password v1:");
    mix(password);
    // A few extra rounds (cheap; it only has to keep the plain text off the wire and the server).
    for (int i = 0; i < 64; ++i) {
        h ^= h >> 29;
        h *= 0xbf58476d1ce4e5b9ull;
        h ^= h >> 32;
    }
    return h ? h : 1;
}

std::string makeInviteLink(const std::string& code, const std::string& server) {
    std::string s = "opend2k://join/" + code;
    if (!server.empty()) s += "?server=" + server;
    return s;
}

bool parseInvite(const std::string& text, std::string& region, std::string& code, std::string& server) {
    server.clear();
    region.clear();
    std::string t = text;
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
    while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(0, 1);
    const auto join = t.find("/join/");
    if (join == std::string::npos) return parseRoomCode(t, region, code);
    const std::string lower = [&] {
        std::string l = t.substr(0, join);
        for (char& c : l) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return l;
    }();
    if (lower.rfind("opend2k:", 0) != 0 && lower.rfind("https://", 0) != 0 && lower.rfind("http://", 0) != 0) return false;
    std::string rest = t.substr(join + 6);
    std::string query;
    if (const auto q = rest.find_first_of("?#"); q != std::string::npos) {
        query = rest.substr(q + 1);
        rest = rest.substr(0, q);
    }
    while (!rest.empty() && rest.back() == '/') rest.pop_back();
    if (!parseRoomCode(rest, region, code)) return false;
    for (std::size_t p = 0; p < query.size();) {
        const std::size_t amp = std::min(query.find('&', p), query.size());
        const std::string kv = query.substr(p, amp - p);
        if (kv.rfind("server=", 0) == 0) server = kv.substr(7);
        p = amp + 1;
    }
    std::string host;
    std::uint16_t port = 0;
    if (!server.empty() && !splitHostPort(server, host, port, kDefaultServerPort)) server.clear();
    return true;
}

}  // namespace opend2k
