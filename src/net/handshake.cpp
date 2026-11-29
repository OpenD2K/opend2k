#include "net/handshake.hpp"

#include "net/protocol.hpp"

#include <cstdio>

namespace d2k::net {

namespace {
std::string hex(std::uint64_t v) {
    char b[24];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return b;
}
}  // namespace

HostWait::HostWait(Transport& t, game::MpStart start, std::uint64_t rulesHash)
    : t_(t), start_(std::move(start)), rulesHash_(rulesHash) {
    slots_.resize(start_.players.size());
    for (std::size_t p = 0; p < start_.players.size(); ++p)
        start_.players[p].peer = p == 0 ? 0 : -1;
}

int HostWait::joined() const {
    int n = 1;
    for (int p = 1; p < start_.humanCount(); ++p) n += slots_[static_cast<std::size_t>(p)].peer >= 0;
    return n;
}

void HostWait::poll(std::uint64_t) {
    int peer = -1;
    std::vector<std::uint8_t> d;
    while (t_.receive(peer, d)) {
        if (messageType(d) != MsgType::Hello) continue;  // (Abort before the start: just a lost joiner)
        HelloMsg h;
        try {
            h = decodeHello(d);
        } catch (const game::SaveError&) {
            continue;
        }
        int slot = -1;
        for (int p = 1; p < start_.humanCount(); ++p)
            if (slots_[static_cast<std::size_t>(p)].peer == peer) slot = p;
        if (slot < 0) {
            std::string why;
            if (h.protocol != kNetProtocol)
                why = "version mismatch: the host runs network protocol " + std::to_string(kNetProtocol) + ", you run " +
                      std::to_string(h.protocol) + " (use the same OpenD2K build)";
            else if (h.rulesHash != rulesHash_)
                why = "game data mismatch: the rules files (data/bin: Templates.bin, VARS.BIN, ...) differ (host " + hex(rulesHash_) +
                      ", you " + hex(h.rulesHash) + ")";
            else if (started_)
                why = "the game has already started";
            else {
                for (int p = 1; p < start_.humanCount() && slot < 0; ++p)
                    if (slots_[static_cast<std::size_t>(p)].peer < 0) slot = p;
                if (slot < 0) why = "the game is full";
            }
            if (!why.empty()) {
                const auto r = encodeReject(why);
                t_.send(peer, r);
                log_.push_back("Refused " + t_.peerName(peer) + ": " + why);
                continue;
            }
            auto& s = slots_[static_cast<std::size_t>(slot)];
            s.peer = peer;
            start_.players[static_cast<std::size_t>(slot)].peer = slot;
            if (!h.name.empty()) start_.players[static_cast<std::size_t>(slot)].name = h.name;
            log_.push_back(start_.players[static_cast<std::size_t>(slot)].name + " joined from " + t_.peerName(peer));
        }
        if (started_) {
            t_.send(peer, slots_[static_cast<std::size_t>(slot)].startMsg);
        } else {
            const auto w = encodeWelcome({slot, joined(), needed()});
            t_.send(peer, w);
        }
    }
    if (!started_ && joined() >= needed()) {
        started_ = true;
        for (int p = 1; p < start_.humanCount(); ++p) {
            auto& s = slots_[static_cast<std::size_t>(p)];
            s.startMsg = encodeStartMsg(p, start_);
            t_.send(s.peer, s.startMsg);
        }
        log_.push_back("Everyone is here: starting");
    }
}

NetConfig HostWait::config() const {
    NetConfig c;
    c.start = start_;
    c.localPlayer = 0;
    c.host = true;
    for (int p = 1; p < start_.humanCount(); ++p) {
        const auto& s = slots_[static_cast<std::size_t>(p)];
        c.links.push_back({s.peer, p, s.startMsg});
    }
    return c;
}

JoinWait::JoinWait(Transport& t, int hostPeer, std::string name, std::uint64_t rulesHash, std::uint64_t nowMs,
                   std::uint32_t timeoutMs)
    : t_(t), host_(hostPeer), name_(std::move(name)), rulesHash_(rulesHash), begin_(nowMs), timeout_(timeoutMs) {}

void JoinWait::poll(std::uint64_t now) {
    if (state_ == State::Started || state_ == State::Rejected || state_ == State::TimedOut) return;
    int peer = -1;
    std::vector<std::uint8_t> d;
    while (t_.receive(peer, d)) {
        if (peer != host_) continue;
        const auto type = messageType(d);
        if (!type) continue;
        try {
            if (*type == MsgType::Welcome) {
                const WelcomeMsg w = decodeWelcome(d);
                state_ = State::Waiting;
                joined_ = w.joined;
                needed_ = w.needed;
                begin_ = now;  // (connected: wait for the other players as long as it takes)
            } else if (*type == MsgType::Reject) {
                error_ = decodeReject(d);
                state_ = State::Rejected;
                return;
            } else if (*type == MsgType::Start) {
                const StartMsg s = decodeStartMsg(d);
                start_ = s.start;
                player_ = s.player;
                state_ = State::Started;
                return;
            }
        } catch (const game::SaveError& e) {
            // A START we cannot read: another version (the host would have refused a HELLO of another protocol).
            if (*type == MsgType::Start) {
                error_ = std::string("cannot read the host's game start (") + e.what() + "): use the same OpenD2K build";
                state_ = State::Rejected;
                return;
            }
        }
    }
    if (state_ == State::Connecting && now - begin_ > timeout_) {
        error_ = "no answer from the host (check the address, that the host is waiting, and its firewall / UDP port)";
        state_ = State::TimedOut;
        return;
    }
    if (lastHello_ == 0 || now - lastHello_ >= 250) {  // also while Waiting: keeps the slot alive, re-asks for a lost START
        const auto h = encodeHello({kNetProtocol, rulesHash_, name_});
        t_.send(host_, h);
        lastHello_ = now;
    }
}

NetConfig JoinWait::config() const {
    NetConfig c;
    c.start = start_;
    c.localPlayer = player_;
    c.host = false;
    c.links.push_back({host_, 0, {}});
    return c;
}

void JoinWait::abort(const std::string& reason) {
    const auto a = encodeAbort(player_, reason);
    for (int i = 0; i < 5; ++i) t_.send(host_, a);
}

}  // namespace d2k::net
