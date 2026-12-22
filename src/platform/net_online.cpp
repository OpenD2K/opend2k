// Internet play on the platform side (docs/online-play.md): the NetConnect of an online room (hosted
#include "formats/content_manifest.hpp"
// or joined through an OpenD2K online server of one region), the region choice of the command line,
// the waiting-screen lines. The transport is net::InternetTransport; the lobby and the lockstep are the
// same as for LAN games.

#include "platform/net_game.hpp"

#include "common/rendezvous.hpp"
#include "net/protocol.hpp"
#include "platform/app_update.hpp"
#include "platform/community_menu.hpp"
#include "render/ui_text.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <thread>

namespace d2k::platform {

namespace {

// Pattern "lit0 %s lit1 %s ... litN" (every %s a captured argument, the last literal may be empty = the rest).
bool matchPattern(const std::string& s, const std::string& pat, std::vector<std::string>& args) {
    args.clear();
    std::vector<std::string> lits;
    for (std::size_t from = 0;;) {
        const std::size_t p = pat.find("%s", from);
        if (p == std::string::npos) {
            lits.push_back(pat.substr(from));
            break;
        }
        lits.push_back(pat.substr(from, p - from));
        from = p + 2;
    }
    if (lits.size() < 2 || s.compare(0, lits[0].size(), lits[0]) != 0) return false;
    std::size_t pos = lits[0].size();
    for (std::size_t i = 1; i < lits.size(); ++i) {
        std::size_t e;
        if (i + 1 == lits.size()) {
            if (lits[i].empty()) e = s.size();
            else {
                if (s.size() < pos + lits[i].size() || s.compare(s.size() - lits[i].size(), lits[i].size(), lits[i]) != 0) return false;
                e = s.size() - lits[i].size();
            }
        } else {
            e = s.find(lits[i], pos);
            if (e == std::string::npos) return false;
        }
        args.push_back(s.substr(pos, e - pos));
        pos = e + lits[i].size();
    }
    return true;
}

}  // namespace

namespace {
std::string trNetPlain(const std::string& s);
}  // namespace

// The 1998 CD's data (docs/cd-vs-106.md): a rules mismatch says why when one side is the CD with its own rules (its
// fingerprint) or this machine has the CD's data.
std::string trNet(const std::string& s) {
    std::string out = trNetPlain(s);
    if (s.rfind("game data mismatch", 0) != 0 && s.find(": game data mismatch") == std::string::npos) return out;
    constexpr const char* kCdOwnRules = "17b2c13cd94ee1ad";  // formats::rulesFingerprint of the CD as installed
    if (s.find(kCdOwnRules) != std::string::npos)
        out += std::string(" ") +
               render::tr("One player has game data version 1.00 (the 1998 CD) with its own rules: to play with 1.06 or Gruntmods players, that player chooses Options > Game rules > Game rules (1998 CD data): 1.06 or Auto.");
    else if (formats::installedDataIsCd() && formats::cdRules106())
        out += std::string(" ") +
               render::tr("Your game data is version 1.00 (the 1998 CD), played with the 1.06 rules: it matches 1.06 and Gruntmods 1.6.7 players; the other player's data is different.");
    return out;
}

namespace {
std::string trNetPlain(const std::string& s) {
    if (s.empty() || render::uiLanguage() == 0) return s;
    constexpr const char* rules = "Game rules differ. Host mods [%s]. Guest mods [%s].";
    std::vector<std::string> a;
    if (matchPattern(s, rules, a)) {
        for (auto& arg : a) arg = arg == "none" ? render::tr("none") : uiUtf8(arg);
        return render::trf(rules, a[0].c_str(), a[1].c_str());
    }
    if (const char* t = render::tr(s.c_str()); t != s.c_str() && s != t) return t;
    static const char* const kPatterns[] = {
        "Online server not available (%s): %s", "Online server not available (%s)", "Not a room code or invite link: \"%s\" (e.g. EU-K7QZ3M)",
        "Not a room code: \"%s\" (e.g. EU-K7QZ3M)", "Unknown region \"%s\" in the room code (this game knows: %s)",
        "version mismatch: the host runs network protocol %s, you run %s (use the same OpenD2K build)",
        "game data mismatch: the rules files (data/bin: Templates.bin, VARS.BIN, ...) differ%s",
        "cannot read the host's game (%s): use the same OpenD2K build", "cannot create a UDP socket: %s", "cannot use UDP port %s: %s",
        "cannot find the address of \"%s\"", "bad address \"%s\" (HOST or HOST:PORT)",
        "Missing original game data: install the game data (%s)", "the joiner cancelled: %s",
        "the received files do not match the host's (fingerprint %s, host %s)",
        "%s cannot play this map: that player's game plays maps up to %s x %s."};
    for (const char* pat : kPatterns) {
        if (!matchPattern(s, pat, a)) continue;
        for (auto& arg : a) arg = uiUtf8(arg);
        if (a.size() == 1) return render::trf(pat, a[0].c_str());
        if (a.size() == 3) return render::trf(pat, a[0].c_str(), a[1].c_str(), a[2].c_str());
        return render::trf(pat, a[0].c_str(), a[1].c_str());
    }
    return s;
}
}  // namespace

std::string trRegion(const net::OnlineRegion& r) { return render::tr(net::regionLabel(r)); }

namespace {
std::uint64_t steadyNowMs() {
    using namespace std::chrono;
    return static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}
}  // namespace

// What the online room shows / counts as its map: the mission title for a co-op campaign, else the map title.
std::string onlineRoomMap(const net::LobbySettings& set) {
    return set.mode == net::LobbyMode::CoopCampaign ? (set.missionTitle.empty() ? set.mission : set.missionTitle)
                                                    : (set.mapTitle.empty() ? set.map : set.mapTitle);
}

std::vector<net::OnlineRegion> onlineRegionsOf(const Settings& s) { return net::parseRegionList(s.mpServers); }

std::vector<net::OnlineRegion> onlineRegionsOf(const Options& o, const Settings& s) {
    return net::parseRegionList(!o.mpServer.empty() ? o.mpServer : s.mpServers);
}

std::unique_ptr<NetConnect> NetConnect::hostOnline(const net::LobbySettings& set, const net::LobbyPlayer& me, const OnlineHost& online,
                                                   const net::RulesInfo& rulesInfo, std::string& error) {
    auto t = std::make_unique<net::InternetTransport>();
    if (!t->open(online.server, error)) return nullptr;
    if (online.relayOnly) t->setPunchEnabled(false);
    net::OnlineRoom room;
    const std::string roomName = online.roomName.empty() ? render::trf("%s's game", uiUtf8(me.name).c_str()) : online.roomName;
    room.name = multiplayerWireText(roomName, opend2k::kMaxNameLength);
    room.map = onlineRoomMap(set);
    room.version = appVersion();
    room.password = online.password;
    room.isPublic = online.isPublic;
    room.mode = static_cast<std::uint8_t>(set.mode);
    room.players = 1;
    room.maxPlayers = static_cast<std::uint8_t>(std::clamp(set.maxPlayers, 2, net::kLobbyMaxRows));
    t->host(room);
    auto c = std::make_unique<NetConnect>();
    c->online_ = t.get();
    c->regions_ = online.regions;
    c->address_ = online.server;
    c->t_ = std::move(t);
    net::LobbyPlayer host = me;
    host.name = multiplayerWireText(me.name, 32);
    c->rulesInfo_ = rulesInfo;
    c->host_ = std::make_unique<net::LobbyHost>(*c->t_, set, std::move(host), rulesInfo);
    return c;
}

std::unique_ptr<NetConnect> NetConnect::joinOnline(const std::string& server, const std::string& code, const std::string& password,
                                                   const std::string& name, const net::RulesInfo& rulesInfo, std::uint64_t nowMs, std::string& error,
                                                   bool relayOnly) {
    auto t = std::make_unique<net::InternetTransport>();
    if (!t->open(server, error)) return nullptr;
    if (relayOnly) t->setPunchEnabled(false);
    t->join(code, password);
    if (t->status() == net::InternetTransport::Status::Failed) {
        error = t->error();
        return nullptr;
    }
    auto c = std::make_unique<NetConnect>();
    c->online_ = t.get();
    c->address_ = "room " + t->displayCode();
    c->t_ = std::move(t);
    c->rulesInfo_ = rulesInfo;
    c->join_ = std::make_unique<net::LobbyClient>(*c->t_, /*hostPeer*/ 0, multiplayerWireText(name, 32), rulesInfo, nowMs);
    // The mesh: the START table names every player's machine by its room member id; each becomes a peer of this
    // transport (direct after a punch, else through the room's relay).
    c->join_->setPeerResolver(c->online_->meshResolver());
    return c;
}

std::string NetConnect::inviteLink() const {
    if (!online_ || online_->status() != net::InternetTransport::Status::Ready) return {};
    return net::inviteLinkFor(online_->region(), online_->roomCode(), online_->server(), regions_);
}

void NetConnect::pollOnline() {
    if (online_->status() == net::InternetTransport::Status::Failed) {
        if (error_.empty()) error_ = trNet(online_->error());
        return;
    }
    if (host_) {
        int humans = 0;
        std::vector<std::uint8_t> houses;
        for (const net::LobbyPlayer& p : host_->state().players) {
            humans += p.human ? 1 : 0;
            if (p.human && houses.size() < 8) houses.push_back(static_cast<std::uint8_t>(std::clamp(p.house, 0, 255)));
        }
        online_->setRoomDetails(static_cast<std::uint8_t>(host_->state().set.mode), onlineRoomMap(host_->state().set), houses);
        online_->updateRoom(humans, host_->state().set.maxPlayers, !host_->started());
    }
}

std::string onlinePeerLink(const net::InternetTransport& t, int peer) {
    const int rtt = t.rttMs(peer);
    const std::string ms = rtt >= 0 ? " " + std::to_string(rtt) + " ms" : std::string();
    switch (t.path(peer)) {
    case net::InternetTransport::Path::Direct: return std::string(render::tr("direct")) + ms;
    case net::InternetTransport::Path::Relay: return std::string(render::tr("relayed")) + ms;
    default: return render::tr("connecting");
    }
}

void onlineStatusLines(const net::InternetTransport& t, const std::string& inviteLink, std::vector<std::string>& out) {
    using S = net::InternetTransport::Status;
    if (t.status() == S::Connecting) {
        out.push_back(render::trf("Contacting the online server %s...", t.server().c_str()));
        return;
    }
    if (t.status() != S::Ready) return;
    if (t.isHost()) {
        const char* key = t.roomPublic() ? (t.roomHasPassword() ? "Room code: %s (public), password" : "Room code: %s (public)")
                                          : (t.roomHasPassword() ? "Room code: %s (private), password" : "Room code: %s (private)");
        out.push_back(render::trf(key, t.displayCode().c_str()));
        if (!inviteLink.empty()) out.push_back(render::trf("Invite link: %s", inviteLink.c_str()));
    } else {
        out.push_back(render::trf("Room %s on %s", t.displayCode().c_str(), t.server().c_str()));
    }
    std::string links;
    for (int p = 0; p < t.peerCount(); ++p) links += (links.empty() ? "" : ", ") + onlinePeerLink(t, p);
    out.push_back(render::trf("Connection: %s", links.empty() ? render::tr("waiting for players") : links.c_str()));
    if (t.serverLost()) out.push_back(render::tr("The online server does not answer (direct connections keep working)"));
}

// --- the command line ------------------------------------------------------------------------

namespace {

// The hosting region: --region / the saved choice, else the only one, else the lowest ping (asked now, up to 3 s).
bool pickHostRegion(const Options& o, const Settings& s, const std::vector<net::OnlineRegion>& regions, net::OnlineRegion& out,
                    std::string& error) {
    const std::string want = opend2k::normalizeRegion(!o.mpRegion.empty() ? o.mpRegion : s.mpRegion);
    const std::string raw = !o.mpRegion.empty() ? o.mpRegion : s.mpRegion;  // (the menu saves a server address for a region without an id yet)
    if (!want.empty() || !raw.empty())
        for (const net::OnlineRegion& r : regions)
            if ((!want.empty() && r.id == want) || r.server == raw) {
                out = r;
                return true;
            }
    if (regions.size() == 1) {
        out = regions.front();
        return true;
    }
    net::RegionDirectory dir;
    const std::uint64_t t0 = steadyNowMs();
    if (!dir.start(regions, net::kNetProtocol, t0)) {
        error = "cannot open a UDP socket";
        return false;
    }
    while (steadyNowMs() - t0 < 3000) {
        dir.poll(steadyNowMs());
        if (dir.settled() && (want.empty() || dir.find(want) >= 0)) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    for (const auto& r : dir.regions()) {
        const char* st = r.status == net::RegionDirectory::Status::Offline ? "offline" : r.status == net::RegionDirectory::Status::Full ? "full" : "online";
        SDL_Log("mp: region %s (%s): %s, ping %d ms", r.region.id.c_str(), r.region.server.c_str(), st, r.pingMs);
    }
    const int pick = !want.empty() ? dir.find(want) : dir.best();
    if (pick < 0) {
        error = !want.empty() ? "no online server for region " + want
                              : net::onlineServerUnavailable(regions.empty() ? std::string("?") : regions.front().server) + " (no region answers)";
        return false;
    }
    out = dir.regions()[static_cast<std::size_t>(pick)].region;
    return true;
}

}  // namespace

std::unique_ptr<NetConnect> hostFromOptions(const Options& o, const Settings& s, const net::LobbySettings& set, const net::LobbyPlayer& me,
                                            const net::RulesInfo& rulesInfo, std::string& error) {
    if (!o.online()) return NetConnect::host(set, me, static_cast<std::uint16_t>(o.mpPort), rulesInfo, error);
    const auto regions = onlineRegionsOf(o, s);
    net::OnlineRegion region;
    if (!pickHostRegion(o, s, regions, region, error)) return nullptr;
    NetConnect::OnlineHost oh;
    oh.server = region.server;
    oh.isPublic = o.mpRoom != "private";
    oh.password = o.mpRoomPassword;
    oh.roomName = o.mpRoomName;
    oh.relayOnly = o.mpNoPunch || s.mpRelayOnly;
    oh.regions = regions;
    SDL_Log("mp: hosting on region %s (%s)%s", region.id.c_str(), region.server.c_str(), oh.relayOnly ? ", relay only" : "");
    return NetConnect::hostOnline(set, me, oh, rulesInfo, error);
}

std::unique_ptr<NetConnect> joinFromOptions(const Options& o, const Settings& s, const std::string& name, const net::RulesInfo& rulesInfo,
                                            std::uint64_t nowMs, std::string& error) {
    if (!o.online()) return NetConnect::join(o.mpJoin, name, rulesInfo, nowMs, error);
    const auto regions = onlineRegionsOf(o, s);
    std::string server, code, regionId;
    const std::string fallback = opend2k::normalizeRegion(!o.mpRegion.empty() ? o.mpRegion : s.mpRegion);
    if (!net::resolveRoom(o.mpJoinRoom, regions, fallback, server, code, regionId, error)) return nullptr;
    SDL_Log("mp: joining room %s on %s", opend2k::displayRoomCode(regionId, code).c_str(), server.c_str());
    return NetConnect::joinOnline(server, code, o.mpRoomPassword, name, rulesInfo, nowMs, error, o.mpNoPunch || s.mpRelayOnly);
}

}  // namespace d2k::platform
