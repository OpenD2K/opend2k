// Internet transport test (docs/online-play.md): net::InternetTransport against an in-process
// opend2k-server core on 127.0.0.1 - private room + password, public list, join by code, NAT punch
// (direct on localhost), punching blocked -> relay, a direct path going silent -> relay, refusals,
// an unreachable server. One shared test clock drives the server and both clients; the sockets are
// real. No game data needed (CI). tools/mp/online_test.py plays real games through the server.

#include "net/internet_transport.hpp"
#include "net/online_regions.hpp"
#include "net/protocol.hpp"

#include "common/udp_socket.hpp"
#include "src/server_core.hpp"

#include <chrono>
#include <deque>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

using namespace d2k::net;
using opend2k::Endpoint;

namespace {

int gFailed = 0, gChecks = 0;
#define CHECK(c)                                                     \
    do {                                                             \
        ++gChecks;                                                   \
        if (!(c)) {                                                  \
            ++gFailed;                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
        }                                                            \
    } while (0)

std::uint64_t gNow = 1000;

struct Server {
    opend2k::UdpSocket sock;
    opend2k::ServerCore core;
    std::string address;
    int latencyMs = 0;  // simulated distance: answers held this long (test clock)
    std::deque<std::pair<std::uint64_t, opend2k::Outgoing>> held;
    explicit Server(opend2k::ServerConfig cfg = {}, int latency = 0) : core(cfg, 7), latencyMs(latency) {}
    bool open(std::uint16_t first = 47260) {
        std::string err;
        for (std::uint16_t port = first; port < first + 20; ++port)
            if (sock.open(port, err, (127u << 24) | 1)) {
                address = "127.0.0.1:" + std::to_string(port);
                return true;
            }
        std::printf("cannot open a server socket: %s\n", err.c_str());
        return false;
    }
    void pump() {
        Endpoint from;
        std::vector<std::uint8_t> d;
        std::vector<opend2k::Outgoing> out;
        while (sock.receiveFrom(from, d)) {
            out.clear();
            core.handle(from, d, gNow, out);
            for (auto& o : out) held.emplace_back(gNow + static_cast<std::uint64_t>(latencyMs), std::move(o));
        }
        while (!held.empty() && held.front().first <= gNow) {
            sock.sendTo(held.front().second.to, held.front().second.data);
            held.pop_front();
        }
        core.tick(gNow);
    }
};

struct Client {
    InternetTransport t;
    std::vector<std::pair<int, std::vector<std::uint8_t>>> inbox;
    Client() { t.setClock([] { return gNow; }); }
    void pump() {
        int peer = -1;
        std::vector<std::uint8_t> d;
        while (t.receive(peer, d)) inbox.emplace_back(peer, d);
        t.service();
    }
};

// Advances the shared clock by `ms` in 10 ms steps, pumping everybody (more servers: `extra`).
std::vector<Server*> gExtra;
std::vector<RegionDirectory*> gDirs;
void run(Server& s, std::vector<Client*> cs, std::uint64_t ms) {
    for (std::uint64_t t = 0; t < ms; t += 10) {
        gNow += 10;
        for (int k = 0; k < 2; ++k) {
            s.pump();
            for (Server* x : gExtra) x->pump();
            for (RegionDirectory* d : gDirs) d->poll(gNow);
            for (Client* c : cs) c->pump();
            std::this_thread::sleep_for(std::chrono::microseconds(300));
        }
    }
}

// The public list of one server through a RegionDirectory.
std::vector<opend2k::RoomListing> listOf(Server& s, bool& online) {
    RegionDirectory dir;
    dir.start({{"", "", s.address}}, kNetProtocol, gNow);
    gDirs.push_back(&dir);
    for (int i = 0; i < 300 && !(dir.settled() && (!dir.anyOnline() || dir.regions()[0].listed)); ++i) run(s, {}, 10);
    gDirs.clear();
    online = dir.anyOnline();
    return dir.regions()[0].games;
}

std::vector<std::uint8_t> msg(const std::string& s) { return std::vector<std::uint8_t>(s.begin(), s.end()); }

bool got(const Client& c, int peer, const std::string& s) {
    for (const auto& [p, d] : c.inbox)
        if ((peer < 0 || p == peer) && d == msg(s)) return true;
    return false;
}

void testPrivateRoomPunch(Server& s) {
    Client host, join;
    std::string err;
    CHECK(host.t.open(s.address, err));
    OnlineRoom room;
    room.name = "Private test";
    room.map = "2PLAY1";
    room.isPublic = false;
    room.password = "dune";
    host.t.host(room);
    run(s, {&host}, 100);
    CHECK(host.t.status() == InternetTransport::Status::Ready && host.t.roomCode().size() == 6);
    // Not in the public list.
    bool online = false;
    CHECK(listOf(s, online).empty() && online);
    // Join by code (lower case, dashed) with the password.
    CHECK(join.t.open(s.address, err));
    const std::string code = host.t.roomCode();
    std::string typed = code.substr(0, 3) + "-" + code.substr(3);
    for (char& c : typed) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    join.t.join(typed, "dune");
    run(s, {&host, &join}, 100);
    CHECK(join.t.status() == InternetTransport::Status::Ready && join.t.roomCode() == code);
    // Datagrams flow at once (relayed while punching), the punch answers within a few probes: direct.
    join.t.send(0, msg("hello host"));
    run(s, {&host, &join}, 50);
    CHECK(got(host, -1, "hello host"));
    const int peer = host.inbox.empty() ? -1 : host.inbox.back().first;
    host.t.send(peer, msg("hello joiner"));
    run(s, {&host, &join}, 1000);
    CHECK(got(join, 0, "hello joiner"));
    CHECK(join.t.path(0) == InternetTransport::Path::Direct && host.t.path(peer) == InternetTransport::Path::Direct);
    CHECK(host.t.pathSummary() == "direct" && join.t.pathSummary() == "direct");
    CHECK(join.t.rttMs(0) >= 0 && host.t.rttMs(peer) >= 0);  // the probes measure the round trip
    const std::uint64_t relayedBefore = join.t.relayedBytes();
    for (int i = 0; i < 50; ++i) join.t.send(0, msg("d" + std::to_string(i)));
    run(s, {&host, &join}, 50);
    CHECK(got(host, peer, "d49") && join.t.relayedBytes() == relayedBefore && join.t.directBytes() > 0);

    // The direct path goes silent (as a NAT mapping that expired): both fall back to the relay.
    host.t.setPunchEnabled(false);  // (drops direct datagrams from now on)
    run(s, {&host, &join}, 6000);
    CHECK(join.t.path(0) == InternetTransport::Path::Relay && host.t.path(peer) == InternetTransport::Path::Relay);
    host.inbox.clear();
    join.t.send(0, msg("via relay again"));
    run(s, {&host, &join}, 50);
    CHECK(got(host, peer, "via relay again"));
    // The path answers again (the peer was only busy): the re-probes bring both back to direct.
    host.t.setPunchEnabled(true);
    run(s, {&host, &join}, 2500);
    CHECK(join.t.path(0) == InternetTransport::Path::Direct && host.t.path(peer) == InternetTransport::Path::Direct);
    // Loading pause: the joiner reads nothing for 8 s while the host keeps sending; once it reads, the queued
    // datagrams count before any silence verdict, so its path stays direct.
    for (int i = 0; i < 8; ++i) {
        gNow += 1000;
        host.t.send(peer, msg("while loading " + std::to_string(i)));
        s.pump();
        host.pump();
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    s.pump();  // (the in-process server forwards what the host relayed after its own silence verdict)
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
    join.pump();
    CHECK(got(join, 0, "while loading 0") && got(join, 0, "while loading 7") && join.t.path(0) == InternetTransport::Path::Direct);
    join.t.leave();
    host.t.leave();
    run(s, {}, 50);
    CHECK(!s.core.hasRoom(code));
}

void testRelayOnly(Server& s) {
    Client host, join;
    std::string err;
    CHECK(host.t.open(s.address, err) && join.t.open(s.address, err));
    host.t.setPunchEnabled(false);
    join.t.setPunchEnabled(false);
    OnlineRoom room;
    room.name = "Public test";
    room.map = "4PLAY1";
    room.maxPlayers = 4;
    host.t.host(room);
    run(s, {&host}, 100);
    // Listed.
    bool online = false;
    const auto rooms = listOf(s, online);
    CHECK(rooms.size() == 1);
    if (!rooms.empty()) CHECK(rooms[0].code == host.t.roomCode() && rooms[0].name == "Public test" && rooms[0].maxPlayers == 4);
    join.t.join(host.t.roomCode(), "");
    run(s, {&host, &join}, 100);
    CHECK(join.t.status() == InternetTransport::Status::Ready);
    join.t.send(0, msg("first"));
    run(s, {&host, &join}, 50);
    CHECK(got(host, -1, "first"));
    const int peer = host.inbox.empty() ? -1 : host.inbox.back().first;
    run(s, {&host, &join}, 4500);  // the punch window runs out: relay for good
    CHECK(join.t.path(0) == InternetTransport::Path::Relay && host.t.path(peer) == InternetTransport::Path::Relay);
    host.inbox.clear();
    join.inbox.clear();
    for (int i = 0; i < 100; ++i) {
        join.t.send(0, msg("j" + std::to_string(i)));
        host.t.send(peer, msg("h" + std::to_string(i)));
        if (i % 10 == 9) run(s, {&host, &join}, 10);
    }
    run(s, {&host, &join}, 50);
    CHECK(host.inbox.size() == 100 && join.inbox.size() == 100);
    CHECK(join.t.directBytes() == 0 && join.t.relayedBytes() > 0 && host.t.pathSummary() == "relay");
    CHECK(join.t.rttMs(0) >= 0);  // measured through the relay
    // A started game leaves the list and takes no more joiners.
    host.t.updateRoom(2, 4, false);
    run(s, {&host, &join}, 50);
    Client late;
    CHECK(late.t.open(s.address, err));
    late.t.join(host.t.roomCode(), "");
    run(s, {&host, &join, &late}, 100);
    CHECK(late.t.status() == InternetTransport::Status::Failed && late.t.error().find("already started") != std::string::npos);
}

void testRefusals(Server& s) {
    Client host, join, nobody;
    std::string err;
    CHECK(host.t.open(s.address, err) && join.t.open(s.address, err));
    OnlineRoom room;
    room.isPublic = false;
    room.password = "é";
    host.t.host(room);
    run(s, {&host}, 100);
    // The passwords used the same legacy byte in two different code pages.
    join.t.join(host.t.roomCode(), "й");
    run(s, {&host, &join}, 100);
    CHECK(join.t.status() == InternetTransport::Status::Failed && join.t.error() == "Wrong password");
    Client bad;
    CHECK(bad.t.open(s.address, err));
    bad.t.join("not a code", "");
    CHECK(bad.t.status() == InternetTransport::Status::Failed);
    // No server on that port: "Online server not available" after the connect timeout.
    CHECK(nobody.t.open("127.0.0.1:47299", err));
    nobody.t.join("ABCDEF", "");
    run(s, {&nobody}, 6000);
    CHECK(nobody.t.status() == InternetTransport::Status::Failed && nobody.t.error().find("Online server not available") == 0);
    RegionDirectory dir;
    dir.start({{"EU", "Europe", "127.0.0.1:47299"}}, kNetProtocol, gNow);
    for (int i = 0; i < 400 && !dir.settled(); ++i) {
        gNow += 10;
        dir.poll(gNow);
    }
    CHECK(dir.settled() && !dir.anyOnline() && dir.best() < 0 && dir.regions()[0].status == RegionDirectory::Status::Offline);
}

// Three servers as fake regions (US near, EU 30 ms, AS 80 ms away) + one that is not there: pings, the
// automatic choice, the merged list sorted by ping, region codes, a game through a non-default region.
void testRegions(Server& us) {
    opend2k::ServerConfig ce, ca, cf;
    ce.region = "EU";
    ca.region = "AS";
    cf.region = "KR";
    cf.maxRooms = 1;
    Server eu(ce, 30), as(ca, 80), full(cf, 5);
    CHECK(eu.open(47281) && as.open(47301) && full.open(47321));
    gExtra = {&eu, &as, &full};
    const std::vector<OnlineRegion> list = {{"US", "America", us.address}, {"EU", "Europe", eu.address}, {"AS", "Asia", as.address},
                                            {"KR", "Korea", full.address}, {"XX", "Nowhere", "127.0.0.1:47299"}};
    // Fill the "full" region's only room slot.
    Client filler;
    std::string err;
    CHECK(filler.t.open(full.address, err));
    OnlineRoom privateRoom;
    privateRoom.isPublic = false;
    filler.t.host(privateRoom);
    run(us, {&filler}, 100);
    // Two public games in AS and EU.
    Client hostAs, hostEu, join;
    CHECK(hostAs.t.open(as.address, err) && hostEu.t.open(eu.address, err) && join.t.open(as.address, err));
    OnlineRoom ra;
    ra.name = "Arrakeen";
    hostAs.t.host(ra);
    OnlineRoom re;
    re.name = "Carthag";
    hostEu.t.host(re);
    run(us, {&filler, &hostAs, &hostEu}, 400);
    CHECK(hostAs.t.status() == InternetTransport::Status::Ready && hostAs.t.region() == "AS" && hostAs.t.displayCode() == "AS-" + hostAs.t.roomCode());
    CHECK(hostEu.t.region() == "EU");
    // Ping every region.
    RegionDirectory dir;
    dir.start(list, kNetProtocol, gNow);
    gDirs = {&dir};
    for (int i = 0; i < 400; ++i) {
        run(us, {&filler, &hostAs, &hostEu}, 10);
        bool lists = true;
        for (const auto& r : dir.regions()) lists = lists && (r.status == RegionDirectory::Status::Offline || r.listed);
        if (dir.settled() && lists) break;
    }
    const auto& R = dir.regions();
    CHECK(R.size() == 5 && dir.settled());
    CHECK(R[0].status == RegionDirectory::Status::Online && R[1].status == RegionDirectory::Status::Online && R[2].status == RegionDirectory::Status::Online);
    CHECK(R[3].status == RegionDirectory::Status::Full && R[4].status == RegionDirectory::Status::Offline);
    CHECK(R[0].pingMs < R[1].pingMs && R[1].pingMs < R[2].pingMs && R[1].pingMs >= 30 && R[2].pingMs >= 80);
    CHECK(dir.best() == 0);  // the nearest region that takes rooms (KR is full)
    const auto games = dir.games();
    CHECK(games.size() == 2);
    if (games.size() == 2) CHECK(games[0].region == 1 && games[0].room.name == "Carthag" && games[1].region == 2 && games[1].room.name == "Arrakeen");
    // Join the AS room by its region code: resolved to the AS server.
    std::string server, code, regionId;
    CHECK(resolveRoom("as-" + hostAs.t.roomCode(), list, "US", server, code, regionId, err) && server == as.address && regionId == "AS");
    CHECK(!resolveRoom("ZZ-" + hostAs.t.roomCode(), list, "US", server, code, regionId, err) && err.find("Unknown region") == 0);
    CHECK(resolveRoom(hostAs.t.roomCode(), list, "EU", server, code, regionId, err) && server == eu.address);  // bare code: the chosen region
    CHECK(inviteLinkFor("AS", "ABCDEF", as.address, list) == "opend2k://join/AS-ABCDEF");
    CHECK(inviteLinkFor("AS", "ABCDEF", "10.1.1.1:47200", list) == "opend2k://join/AS-ABCDEF?server=10.1.1.1:47200");
    join.t.setPunchEnabled(false);  // relayed through the far region
    join.t.join("AS-" + hostAs.t.roomCode(), "");
    run(us, {&hostAs, &join}, 400);
    CHECK(join.t.status() == InternetTransport::Status::Ready && join.t.displayCode() == "AS-" + hostAs.t.roomCode());
    join.t.send(0, msg("through Asia"));
    run(us, {&hostAs, &join}, 300);
    CHECK(got(hostAs, -1, "through Asia"));
    run(us, {&hostAs, &join}, 5000);
    CHECK(join.t.path(0) == InternetTransport::Path::Relay && join.t.rttMs(0) >= 160);  // 2 x 80 ms through the AS relay
    gDirs.clear();
    gExtra.clear();
}

}  // namespace

int main() {
    Server s;
    if (!s.open()) return 1;
    testPrivateRoomPunch(s);
    testRelayOnly(s);
    testRefusals(s);
    testRegions(s);
    std::printf("online_test: %d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
